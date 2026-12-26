/* Rotas de /api/auth: cadastro, login, logout e sessão (decisão 0013). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <sodium.h>

#include "api_internal.h"
#include "chart_json.h"

_Static_assert(sizeof((User){0}.email) >= AUTH_EMAIL_MAX + 1, "User.email");
_Static_assert(sizeof((User){0}.password_hash) >= AUTH_HASH_MAX, "User.password_hash");
_Static_assert(sizeof((Session){0}.csrf_token) >= AUTH_TOKEN_TEXT, "Session.csrf_token");

#define COOKIE_DEV "algedi_session"
#define COOKIE_PROD "__Host-algedi_session"
/* Cadastros: no máximo REGISTER_PER_EMAIL tentativas por e-mail por hora e
   REGISTER_GLOBAL_PER_MIN no servidor inteiro por minuto. */
#define REGISTER_PER_EMAIL 3
#define REGISTER_EMAIL_WINDOW 3600
#define REGISTER_GLOBAL_PER_MIN 20
/* Linhas do limitador sem falha há mais de um dia são expurgadas. */
#define ATTEMPT_RETENTION (24 * 3600)

/* --- limitador ------------------------------------------------------------ */

typedef enum { RESERVE_OK, RESERVE_LOCKED, RESERVE_ERR } Reserve;

/*
 * Reserva uma tentativa de forma atômica (BEGIN IMMEDIATE), antes do Argon2:
 * requisições simultâneas não leem o mesmo contador. A tentativa já conta
 * como falha; o login certo apaga a linha. Falhas são esquecidas depois de
 * window segundos de silêncio após o fim do último bloqueio. lock: espera
 * (s) a partir desta tentativa, dado o total de falhas.
 */
static Reserve reserve_attempt(sqlite3 *db, const unsigned char key[32], int64_t now, int64_t window,
                               int64_t (*lock)(const Api *, int), const Api *api, int64_t *retry)
{
    int failures;
    int64_t locked_until, last;
    if (!db_begin(db)) {
        return RESERVE_ERR;
    }
    if (attempt_get(db, key, &failures, &locked_until, &last) == REPO_ERR_DB) {
        db_rollback(db);
        return RESERVE_ERR;
    }
    if (locked_until > now) {
        db_rollback(db);
        *retry = locked_until - now;
        return RESERVE_LOCKED;
    }
    if (now - last >= window && now - locked_until >= window) {
        failures = 0;
    }
    failures++;
    int64_t wait = lock(api, failures);
    if (attempt_put(db, key, failures, now, wait ? now + wait : 0) != REPO_OK || !db_commit(db)) {
        db_rollback(db);
        return RESERVE_ERR;
    }
    return RESERVE_OK;
}

static int64_t login_lock(const Api *api, int failures)
{
    return auth_lock_seconds(failures, api->login_free_failures);
}

static int64_t register_lock(const Api *api, int failures)
{
    (void)api;
    return failures >= REGISTER_PER_EMAIL ? REGISTER_EMAIL_WINDOW : 0;
}

/* Teto de Argon2 simultâneos: o resto das threads fica livre para as outras
   rotas. false: ocupado (já respondeu 503). */
static bool hashing_enter(Api *api, ApiResponse *res)
{
    if (atomic_fetch_add(&api->hashing, 1) >= api->max_pending) {
        atomic_fetch_sub(&api->hashing, 1);
        respond_error(res, 503, "busy", "Servidor ocupado. Tente de novo em instantes.");
        return false;
    }
    return true;
}

static void hashing_leave(Api *api)
{
    atomic_fetch_sub(&api->hashing, 1);
}
/* last_seen_at é atualizado no máximo a cada 5 minutos. */
#define TOUCH_INTERVAL 300

static const char *cookie_name(const Api *api)
{
    return api->secure_cookies ? COOKIE_PROD : COOKIE_DEV;
}

static bool is_write_method(const char *m)
{
    return strcmp(m, "GET") != 0 && strcmp(m, "HEAD") != 0;
}

/* --- origem e cookies ---------------------------------------------------- */

/* Origin e Sec-Fetch-Site: só a própria origem (protege login e cadastro,
   que não têm sessão nem CSRF). Sem Origin (clientes que não são
   navegadores), passa. */
static bool same_origin(const ApiRequest *req)
{
    if (req->sec_fetch_site && strcmp(req->sec_fetch_site, "cross-site") == 0) {
        return false;
    }
    if (req->origin == NULL) {
        return true;
    }
    const char *o = req->origin;
    if (strncmp(o, "http://", 7) == 0) {
        o += 7;
    } else if (strncmp(o, "https://", 8) == 0) {
        o += 8;
    } else {
        return false; /* inclusive "null" */
    }
    return req->host != NULL && strcmp(o, req->host) == 0;
}

/* Valor do cookie name no cabeçalho Cookie, em out (vazio se ausente). */
static void cookie_value(const char *header, const char *name, char *out, size_t len)
{
    out[0] = '\0';
    size_t n = strlen(name);
    const char *p = header;
    while (p && *p) {
        while (*p == ' ' || *p == ';') {
            p++;
        }
        const char *end = strchr(p, ';');
        size_t seg = end ? (size_t)(end - p) : strlen(p);
        if (seg > n && p[n] == '=' && strncmp(p, name, n) == 0) {
            size_t v = seg - n - 1;
            if (v < len) {
                memcpy(out, p + n + 1, v);
                out[v] = '\0';
            }
            return;
        }
        p = end;
    }
}

static void set_session_cookie(const Api *api, ApiResponse *res, const char *token, long max_age)
{
    snprintf(res->headers, sizeof res->headers,
             "Set-Cookie: %s=%s; Path=/; Max-Age=%ld; HttpOnly; Secure; SameSite=Lax\r\n", cookie_name(api),
             token, max_age);
}

/* --- sessão -------------------------------------------------------------- */

/* Sessão do cookie, se válida. REPO_NOT_FOUND sem cookie ou sessão. */
static RepoStatus current_session(Api *api, sqlite3 *db, const ApiRequest *req, Session *out)
{
    char token[AUTH_TOKEN_TEXT + 1];
    unsigned char hash[32];
    cookie_value(req->cookie, cookie_name(api), token, sizeof token);
    if (!auth_token_hash(token, hash)) {
        return REPO_NOT_FOUND;
    }
    int64_t now = (int64_t)time(NULL);
    RepoStatus rs = session_find(db, hash, now, out);
    if (rs == REPO_OK && now - out->last_seen_at > TOUCH_INTERVAL) {
        session_touch(db, out->id, now);
    }
    return rs;
}

static bool csrf_ok(const ApiRequest *req, const Session *s)
{
    size_t n = strlen(s->csrf_token);
    return req->csrf_token != NULL && n > 0 && strlen(req->csrf_token) == n &&
           sodium_memcmp(req->csrf_token, s->csrf_token, n) == 0;
}

bool api_require_session(Api *api, sqlite3 *db, const ApiRequest *req, ApiResponse *res, Session *out)
{
    RepoStatus rs = current_session(api, db, req, out);
    if (rs == REPO_ERR_DB) {
        respond_error(res, 500, "internal", "Erro interno.");
        return false;
    }
    if (rs != REPO_OK) {
        respond_error(res, 401, "unauthenticated", "Entre na sua conta.");
        return false;
    }
    if (is_write_method(req->method) && !csrf_ok(req, out)) {
        respond_error(res, 403, "csrf_failed", "Requisição recusada (CSRF).");
        return false;
    }
    return true;
}

static cJSON *me_json(const User *u, const char *csrf)
{
    cJSON *j = cJSON_CreateObject();
    cJSON_AddStringToObject(j, "email", u->email);
    cJSON_AddStringToObject(j, "display_name", u->display_name);
    cJSON_AddStringToObject(j, "created_at", u->created_at);
    cJSON_AddStringToObject(j, "csrf_token", csrf);
    return j;
}

/* Cria uma sessão nova (token novo a cada login: sem fixação) e põe o cookie. */
static bool start_session(Api *api, sqlite3 *db, const User *u, ApiResponse *res, char csrf[AUTH_TOKEN_TEXT])
{
    char token[AUTH_TOKEN_TEXT];
    unsigned char hash[32];
    auth_new_token(token);
    auth_new_token(csrf);
    if (!auth_token_hash(token, hash)) {
        return false;
    }
    int64_t now = (int64_t)time(NULL);
    long max_age = (long)api->session_days * 86400L;
    if (session_create(db, u->id, hash, csrf, now, now + max_age) != REPO_OK) {
        return false;
    }
    set_session_cookie(api, res, token, max_age);
    sodium_memzero(token, sizeof token);
    return true;
}

/* --- corpo --------------------------------------------------------------- */

static const char *string_field(const cJSON *root, const char *name)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(root, name);
    return cJSON_IsString(v) ? v->valuestring : NULL;
}

/* Lê o corpo JSON de login/cadastro. NULL se já respondeu o erro. */
static cJSON *read_body(const ApiRequest *req, ApiResponse *res)
{
    if (!same_origin(req)) {
        respond_error(res, 403, "csrf_failed", "Requisição recusada (origem).");
        return NULL;
    }
    if (!is_json(req->content_type)) {
        respond_error(res, 415, "unsupported_media_type", "Envie Content-Type: application/json.");
        return NULL;
    }
    cJSON *root = cJSON_ParseWithLength(req->body ? req->body : "", req->body_len);
    if (!cJSON_IsObject(root)) {
        cJSON_Delete(root);
        respond_error(res, 400, "invalid_json", "JSON inválido.");
        return NULL;
    }
    return root;
}

static void respond_retry(ApiResponse *res, int64_t seconds)
{
    cJSON *err;
    cJSON *root = error_object("too_many_attempts", "Muitas tentativas. Aguarde e tente de novo.", &err);
    cJSON_AddNumberToObject(err, "retry_after_sec", (double)(seconds > 0 ? seconds : 1));
    respond(res, 429, root);
}

static sqlite3 *take_data(Api *api, ApiResponse *res)
{
    sqlite3 *db;
    DbPoolStatus st = db_pool_take(api->data, &db);
    if (st != DB_POOL_OK) {
        respond_error(res, 500, "internal", "Erro interno.");
        return NULL;
    }
    return db;
}

/* --- POST /api/auth/register ---------------------------------------------- */

static bool global_register_allowed(Api *api, int64_t now)
{
    mtx_lock(&api->register_lock);
    if (now / 60 != api->register_window) {
        api->register_window = now / 60;
        api->register_count = 0;
    }
    bool ok = api->register_count < REGISTER_GLOBAL_PER_MIN;
    api->register_count += ok;
    mtx_unlock(&api->register_lock);
    return ok;
}

static void handle_register(Api *api, sqlite3 *db, const ApiRequest *req, ApiResponse *res)
{
    cJSON *root = read_body(req, res);
    if (root == NULL) {
        return;
    }
    char email[AUTH_EMAIL_MAX + 1];
    const char *raw_email = string_field(root, "email");
    const char *password = string_field(root, "password");
    const char *name = string_field(root, "display_name");
    long plen = password ? auth_text_length(password) : -1;
    long nlen = name ? auth_text_length(name) : -1;
    const char *bad = !auth_normalize_email(raw_email, email)                    ? "email"
                      : plen < AUTH_PASSWORD_MIN || plen > AUTH_PASSWORD_MAX ? "password"
                      : nlen < 1 || nlen > AUTH_NAME_MAX                     ? "display_name"
                                                                             : NULL;
    if (bad) {
        cJSON_Delete(root);
        respond_field(res, bad,
                      strcmp(bad, "email") == 0      ? "E-mail inválido."
                      : strcmp(bad, "password") == 0 ? "A senha precisa ter de 10 a 256 caracteres."
                                                     : "O nome precisa ter de 1 a 100 caracteres.");
        return;
    }

    int64_t now = (int64_t)time(NULL);
    unsigned char key[32];
    int64_t retry = 0;
    auth_attempt_key(api->attempt_key, "register", email, key);
    if (!global_register_allowed(api, now)) {
        cJSON_Delete(root);
        fprintf(stderr, "api: limite global de cadastros atingido\n");
        respond_retry(res, 60 - now % 60);
        return;
    }
    Reserve rv = reserve_attempt(db, key, now, REGISTER_EMAIL_WINDOW, register_lock, api, &retry);
    if (rv != RESERVE_OK) {
        cJSON_Delete(root);
        if (rv == RESERVE_LOCKED) {
            respond_retry(res, retry);
        } else {
            respond_error(res, 500, "internal", "Erro interno.");
        }
        return;
    }
    if (!hashing_enter(api, res)) {
        cJSON_Delete(root);
        return;
    }
    char hash[AUTH_HASH_MAX];
    bool hashed = auth_hash_password(&api->params, password, hash);
    hashing_leave(api);
    User u;
    char csrf[AUTH_TOKEN_TEXT];
    RepoStatus rs = REPO_ERR_DB;
    if (hashed && db_begin(db)) {
        rs = user_create(db, email, hash, name, &u);
        if (rs == REPO_OK && (!start_session(api, db, &u, res, csrf) || !db_commit(db))) {
            rs = REPO_ERR_DB;
        }
        if (rs != REPO_OK) {
            db_rollback(db);
        }
    }
    cJSON_Delete(root);
    sodium_memzero(hash, sizeof hash);
    if (rs == REPO_CONFLICT) {
        res->headers[0] = '\0';
        respond_error(res, 409, "email_taken", "Esse e-mail já tem conta.");
        return;
    }
    if (rs != REPO_OK) {
        res->headers[0] = '\0';
        fprintf(stderr, "api: cadastro falhou: %s\n", sqlite3_errmsg(db));
        respond_error(res, 500, "internal", "Erro interno.");
        return;
    }
    respond(res, 201, me_json(&u, csrf));
}

/* --- POST /api/auth/login -------------------------------------------------- */

typedef enum { PASS_OK, PASS_CHANGED, PASS_ERR } PassCheck;

/* Dentro de uma transação: o hash da conta ainda é o que foi verificado? */
static PassCheck hash_unchanged(sqlite3 *db, const User *u)
{
    User now;
    RepoStatus rs = user_find_by_id(db, u->id, &now);
    if (rs == REPO_NOT_FOUND) {
        return PASS_CHANGED;
    }
    if (rs != REPO_OK) {
        return PASS_ERR;
    }
    return strcmp(now.password_hash, u->password_hash) == 0 ? PASS_OK : PASS_CHANGED;
}

static void handle_login(Api *api, sqlite3 *db, const ApiRequest *req, ApiResponse *res)
{
    cJSON *root = read_body(req, res);
    if (root == NULL) {
        return;
    }
    const char *raw_email = string_field(root, "email");
    const char *password = string_field(root, "password");
    if (raw_email == NULL || password == NULL) {
        cJSON_Delete(root);
        respond_field(res, raw_email == NULL ? "email" : "password", "Campo obrigatório.");
        return;
    }
    /* Senha longa demais nem passa pelo Argon2 (custo), mas tem o mesmo
       desfecho que uma senha errada. */
    bool plausible = strlen(password) <= AUTH_PASSWORD_MAX * 4;
    char email[AUTH_EMAIL_MAX + 1];
    if (!auth_normalize_email(raw_email, email)) {
        snprintf(email, sizeof email, "%.*s", AUTH_EMAIL_MAX, raw_email);
        plausible = false;
    }

    int64_t now = (int64_t)time(NULL);
    unsigned char key[32];
    int64_t retry = 0;
    auth_attempt_key(api->attempt_key, "login", email, key);
    Reserve rv = reserve_attempt(db, key, now, api->login_window_sec, login_lock, api, &retry);
    if (rv != RESERVE_OK) {
        cJSON_Delete(root);
        if (rv == RESERVE_LOCKED) {
            respond_retry(res, retry);
        } else {
            respond_error(res, 500, "internal", "Erro interno.");
        }
        return;
    }

    User u;
    RepoStatus found = plausible ? user_find_by_email(db, email, &u) : REPO_NOT_FOUND;
    if (found == REPO_ERR_DB) {
        cJSON_Delete(root);
        respond_error(res, 500, "internal", "Erro interno.");
        return;
    }
    if (!hashing_enter(api, res)) {
        cJSON_Delete(root);
        return;
    }
    /* Sempre um Argon2: o tempo não revela se o e-mail existe. */
    bool ok = auth_verify_password(found == REPO_OK ? u.password_hash : api->dummy_hash,
                                   plausible ? password : "") &&
              found == REPO_OK;
    char rehash[AUTH_HASH_MAX] = "";
    if (ok && auth_needs_rehash(&api->params, u.password_hash) &&
        !auth_hash_password(&api->params, password, rehash)) {
        rehash[0] = '\0';
    }
    hashing_leave(api);
    if (!ok) {
        cJSON_Delete(root);
        /* A falha já foi contada na reserva. */
        if (attempt_purge(db, now - ATTEMPT_RETENTION, now) != REPO_OK) {
            fprintf(stderr, "api: falha ao expurgar login_attempts\n");
        }
        respond_error(res, 401, "unauthenticated", "E-mail ou senha incorretos.");
        return;
    }
    if (attempt_clear(db, key) != REPO_OK) {
        fprintf(stderr, "api: falha ao limpar login_attempts\n");
    }
    cJSON_Delete(root);
    session_purge_expired(db, now);
    /* A senha pode ter mudado durante o Argon2: a sessão só nasce se o hash
       verificado ainda é o da conta (troca de senha encerra as sessões). */
    char csrf[AUTH_TOKEN_TEXT];
    PassCheck pc = db_begin(db) ? hash_unchanged(db, &u) : PASS_ERR;
    if (pc == PASS_OK && rehash[0] && user_set_password_hash(db, u.id, rehash) != REPO_OK) {
        fprintf(stderr, "api: falha ao refazer o hash da senha\n");
    }
    sodium_memzero(rehash, sizeof rehash);
    if (pc != PASS_OK || !start_session(api, db, &u, res, csrf) || !db_commit(db)) {
        db_rollback(db);
        res->headers[0] = '\0';
        if (pc == PASS_CHANGED) {
            respond_error(res, 401, "unauthenticated", "E-mail ou senha incorretos.");
        } else {
            respond_error(res, 500, "internal", "Erro interno.");
        }
        return;
    }
    respond(res, 200, me_json(&u, csrf));
}

/* --- POST /api/auth/logout · GET /api/auth/me ------------------------------ */

static void handle_logout(Api *api, sqlite3 *db, const ApiRequest *req, ApiResponse *res)
{
    Session s;
    RepoStatus rs = current_session(api, db, req, &s);
    if (rs == REPO_ERR_DB) {
        respond_error(res, 500, "internal", "Erro interno.");
        return;
    }
    if (rs == REPO_OK) {
        if (!csrf_ok(req, &s)) {
            respond_error(res, 403, "csrf_failed", "Requisição recusada (CSRF).");
            return;
        }
        if (session_delete(db, s.id) != REPO_OK) {
            respond_error(res, 500, "internal", "Erro interno."); /* sem apagar o cookie */
            return;
        }
    }
    /* Só apaga o cookie de quem mandou um (e da própria origem): um site
       alheio não força o logout com um formulário. */
    char token[AUTH_TOKEN_TEXT + 1];
    cookie_value(req->cookie, cookie_name(api), token, sizeof token);
    if (token[0] != '\0' && same_origin(req)) {
        set_session_cookie(api, res, "", 0);
    }
    respond_empty(res, 204);
}

static void handle_me(Api *api, sqlite3 *db, const ApiRequest *req, ApiResponse *res)
{
    Session s;
    User u;
    if (!api_require_session(api, db, req, res, &s)) {
        return;
    }
    RepoStatus rs = user_find_by_id(db, s.user_id, &u);
    if (rs != REPO_OK) {
        if (rs == REPO_ERR_DB) {
            respond_error(res, 500, "internal", "Erro interno.");
            return;
        }
        respond_error(res, 401, "unauthenticated", "Entre na sua conta.");
        return;
    }
    respond(res, 200, me_json(&u, s.csrf_token));
}

/* --- /api/account ------------------------------------------------------------ */

/* Confere a senha da conta da sessão com o limitador do login (a mesma
   chave). true: senha certa; senão já respondeu (400, 429, 500 ou 503). */
static bool check_password(Api *api, sqlite3 *db, const User *u, const char *password, const char *field,
                           ApiResponse *res)
{
    unsigned char key[32];
    int64_t now = (int64_t)time(NULL), retry = 0;
    auth_attempt_key(api->attempt_key, "login", u->email, key);
    Reserve rv = reserve_attempt(db, key, now, api->login_window_sec, login_lock, api, &retry);
    if (rv != RESERVE_OK) {
        if (rv == RESERVE_LOCKED) {
            respond_retry(res, retry);
        } else {
            respond_error(res, 500, "internal", "Erro interno.");
        }
        return false;
    }
    if (!hashing_enter(api, res)) {
        return false;
    }
    bool ok = password != NULL && strlen(password) <= AUTH_PASSWORD_MAX * 4 &&
              auth_verify_password(u->password_hash, password);
    hashing_leave(api);
    if (!ok) {
        respond_field(res, field, "Senha incorreta.");
        return false;
    }
    if (attempt_clear(db, key) != REPO_OK) {
        fprintf(stderr, "api: falha ao limpar login_attempts\n");
    }
    return true;
}

/* Zera os campos de senha do corpo antes de liberá-lo. */
static void wipe_secrets(cJSON *root)
{
    static const char *const names[] = {"password", "current_password", "new_password"};
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
        cJSON *f = cJSON_GetObjectItemCaseSensitive(root, names[i]);
        if (cJSON_IsString(f)) {
            sodium_memzero(f->valuestring, strlen(f->valuestring));
        }
    }
}

/* Sessão + usuário + corpo JSON, para as rotas de conta com corpo. */
static cJSON *account_body(Api *api, sqlite3 *db, const ApiRequest *req, ApiResponse *res, Session *s, User *u)
{
    if (!api_require_session(api, db, req, res, s)) {
        return NULL;
    }
    RepoStatus rs = user_find_by_id(db, s->user_id, u);
    if (rs != REPO_OK) {
        respond_error(res, rs == REPO_ERR_DB ? 500 : 401, rs == REPO_ERR_DB ? "internal" : "unauthenticated",
                      rs == REPO_ERR_DB ? "Erro interno." : "Entre na sua conta.");
        return NULL;
    }
    if (!is_json(req->content_type)) {
        respond_error(res, 415, "unsupported_media_type", "Envie Content-Type: application/json.");
        return NULL;
    }
    cJSON *root = cJSON_ParseWithLength(req->body ? req->body : "", req->body_len);
    if (!cJSON_IsObject(root)) {
        cJSON_Delete(root);
        respond_error(res, 400, "invalid_json", "JSON inválido.");
        return NULL;
    }
    return root;
}

static void handle_password(Api *api, sqlite3 *db, const ApiRequest *req, ApiResponse *res)
{
    Session s;
    User u;
    cJSON *root = account_body(api, db, req, res, &s, &u);
    if (root == NULL) {
        return;
    }
    const char *current = string_field(root, "current_password");
    const char *next = string_field(root, "new_password");
    long nlen = next ? auth_text_length(next) : -1;
    if (nlen < AUTH_PASSWORD_MIN || nlen > AUTH_PASSWORD_MAX) {
        wipe_secrets(root);
        cJSON_Delete(root);
        respond_field(res, "new_password", "A senha precisa ter de 10 a 256 caracteres.");
        return;
    }
    if (!check_password(api, db, &u, current, "current_password", res)) {
        wipe_secrets(root);
        cJSON_Delete(root);
        return;
    }
    char hash[AUTH_HASH_MAX];
    bool hashed = hashing_enter(api, res);
    if (!hashed) {
        wipe_secrets(root);
        cJSON_Delete(root);
        return;
    }
    hashed = auth_hash_password(&api->params, next, hash);
    hashing_leave(api);
    wipe_secrets(root);
    cJSON_Delete(root);
    /* Nova senha, todas as sessões encerradas e uma sessão nova para esta,
       se a senha não mudou por outra requisição durante o Argon2. */
    char csrf[AUTH_TOKEN_TEXT];
    PassCheck pc = hashed && db_begin(db) ? hash_unchanged(db, &u) : PASS_ERR;
    bool ok = pc == PASS_OK && user_set_password_hash(db, u.id, hash) == REPO_OK &&
              session_delete_user(db, u.id) == REPO_OK && start_session(api, db, &u, res, csrf) && db_commit(db);
    sodium_memzero(hash, sizeof hash);
    if (!ok) {
        db_rollback(db);
        res->headers[0] = '\0';
        if (pc == PASS_CHANGED) {
            respond_error(res, 409, "conflict", "A senha foi alterada por outra sessão. Entre de novo.");
        } else {
            respond_error(res, 500, "internal", "Erro interno.");
        }
        return;
    }
    respond_empty(res, 204);
}

static cJSON *settings_json(const Settings *st)
{
    cJSON *j = cJSON_CreateObject();
    cJSON_AddStringToObject(j, "theme", st->theme);
    cJSON_AddStringToObject(j, "chart_theme", st->chart_theme);
    cJSON *colors = st->visual_colors_json[0] ? cJSON_Parse(st->visual_colors_json) : NULL;
    cJSON_AddItemToObject(j, "visual_colors", colors ? colors : cJSON_CreateNull());
    cJSON_AddStringToObject(j, "node_type", st->node_type);
    cJSON *parts = cJSON_Parse(st->default_parts_json);
    cJSON_AddItemToObject(j, "default_parts", parts ? parts : cJSON_CreateArray());
    cJSON *moi = st->moieties_json[0] ? cJSON_Parse(st->moieties_json) : NULL;
    cJSON_AddItemToObject(j, "moieties", moi ? moi : cJSON_CreateNull());
    cJSON_AddBoolToObject(j, "show_antiscia", st->show_antiscia);
    cJSON_AddBoolToObject(j, "show_contra_antiscia", st->show_contra_antiscia);
    return j;
}

/* Aceita apenas paletas completas e cores hexadecimais, sem CSS arbitrário. */
static bool valid_palette(const cJSON *obj, const char *const *keys, size_t count)
{
    if (!cJSON_IsObject(obj) || cJSON_GetArraySize(obj) != (int)count) return false;
    for (size_t i = 0; i < count; i++) {
        const cJSON *color = cJSON_GetObjectItemCaseSensitive(obj, keys[i]);
        if (!cJSON_IsString(color) || strlen(color->valuestring) != 7 || color->valuestring[0] != '#' ||
            strspn(color->valuestring + 1, "0123456789abcdefABCDEF") != 6) return false;
    }
    return true;
}

static bool valid_visual_colors(const cJSON *value)
{
    static const char *const planets[] = {"sun", "moon", "mercury", "venus", "mars", "jupiter", "saturn"};
    static const char *const elements[] = {"fire", "earth", "air", "water"};
    static const char *const signs[] = {"aries", "taurus", "gemini", "cancer", "leo", "virgo", "libra", "scorpio", "sagittarius", "capricorn", "aquarius", "pisces"};
    if (!cJSON_IsObject(value) || cJSON_GetArraySize(value) != 4) return false;
    const char *mode = string_field(value, "mode");
    return mode && (!strcmp(mode, "elements") || !strcmp(mode, "signs")) &&
        valid_palette(cJSON_GetObjectItemCaseSensitive(value, "planets"), planets, 7) &&
        valid_palette(cJSON_GetObjectItemCaseSensitive(value, "elements"), elements, 4) &&
        valid_palette(cJSON_GetObjectItemCaseSensitive(value, "signs"), signs, 12);
}

/* Valida o Settings do corpo; devolve o campo inválido ou NULL. */
static const char *parse_settings(const cJSON *root, Settings *out)
{
    const char *theme = string_field(root, "theme");
    const char *node = string_field(root, "node_type");
    if (theme == NULL || (strcmp(theme, "night") != 0 && strcmp(theme, "parchment") != 0)) {
        return "theme";
    }
    if (node == NULL || (strcmp(node, "true") != 0 && strcmp(node, "mean") != 0)) {
        return "node_type";
    }
    snprintf(out->theme, sizeof out->theme, "%s", theme);
    const cJSON *chart_theme_field = cJSON_GetObjectItemCaseSensitive(root, "chart_theme");
    if (chart_theme_field) {
        const char *chart_theme = string_field(root, "chart_theme");
        if (!chart_theme || (strcmp(chart_theme, "system") != 0 && strcmp(chart_theme, "sect") != 0)) {
            return "chart_theme";
        }
        snprintf(out->chart_theme, sizeof out->chart_theme, "%s", chart_theme);
    }
    const cJSON *colors = cJSON_GetObjectItemCaseSensitive(root, "visual_colors");
    if (colors) {
        if (cJSON_IsNull(colors)) out->visual_colors_json[0] = '\0';
        else {
            if (!valid_visual_colors(colors)) return "visual_colors";
            char *serialized = cJSON_PrintUnformatted(colors);
            if (!serialized || strlen(serialized) >= sizeof out->visual_colors_json) {
                cJSON_free(serialized);
                return "visual_colors";
            }
            snprintf(out->visual_colors_json, sizeof out->visual_colors_json, "%s", serialized);
            cJSON_free(serialized);
        }
    }
    snprintf(out->node_type, sizeof out->node_type, "%s", node);
    unsigned mask = 0;
    if (!parse_parts(cJSON_GetObjectItemCaseSensitive(root, "default_parts"), &mask)) {
        return "default_parts";
    }
    /* Regravado pelo servidor: ordem canônica, sem duplicatas. */
    cJSON *clean = cJSON_CreateArray();
    for (int p = 0; p < PART_COUNT; p++) {
        if (mask & PART_BIT(p)) {
            cJSON_AddItemToArray(clean, cJSON_CreateString(chart_part_id(p)));
        }
    }
    char *txt = cJSON_PrintUnformatted(clean);
    cJSON_Delete(clean);
    snprintf(out->default_parts_json, sizeof out->default_parts_json, "%s", txt ? txt : "[]");
    cJSON_free(txt);
    out->moieties_json[0] = '\0';
    const cJSON *moi = cJSON_GetObjectItemCaseSensitive(root, "moieties");
    if (moi && !cJSON_IsNull(moi)) {
        double v[PLANET_COUNT];
        if (!parse_moieties(moi, v)) {
            return "moieties";
        }
        cJSON *m = cJSON_CreateObject();
        for (int p = 0; p < PLANET_COUNT; p++) {
            cJSON_AddNumberToObject(m, chart_planet_id(p), v[p]);
        }
        txt = cJSON_PrintUnformatted(m);
        cJSON_Delete(m);
        snprintf(out->moieties_json, sizeof out->moieties_json, "%s", txt ? txt : "");
        cJSON_free(txt);
    }
    const cJSON *anti = cJSON_GetObjectItemCaseSensitive(root, "show_antiscia");
    const cJSON *contra = cJSON_GetObjectItemCaseSensitive(root, "show_contra_antiscia");
    if (anti && !cJSON_IsBool(anti)) return "show_antiscia";
    if (contra && !cJSON_IsBool(contra)) return "show_contra_antiscia";
    if (anti) out->show_antiscia = cJSON_IsTrue(anti);
    if (contra) out->show_contra_antiscia = cJSON_IsTrue(contra);
    return NULL;
}

static void handle_settings_get(Api *api, sqlite3 *db, const ApiRequest *req, ApiResponse *res)
{
    Session s;
    Settings st;
    if (!api_require_session(api, db, req, res, &s)) {
        return;
    }
    if (settings_get(db, s.user_id, &st) != REPO_OK) {
        respond_error(res, 500, "internal", "Erro interno.");
        return;
    }
    respond(res, 200, settings_json(&st));
}

static void handle_settings_put(Api *api, sqlite3 *db, const ApiRequest *req, ApiResponse *res)
{
    Session s;
    User u;
    cJSON *root = account_body(api, db, req, res, &s, &u);
    if (root == NULL) {
        return;
    }
    Settings st;
    if (settings_get(db, s.user_id, &st) != REPO_OK) {
        cJSON_Delete(root);
        respond_error(res, 500, "internal", "Erro interno.");
        return;
    }
    const char *bad = parse_settings(root, &st);
    cJSON_Delete(root);
    if (bad) {
        respond_field(res, bad, "Valor inválido.");
        return;
    }
    if (settings_put(db, s.user_id, &st) != REPO_OK) {
        respond_error(res, 500, "internal", "Erro interno.");
        return;
    }
    respond(res, 200, settings_json(&st));
}

static void export_done(void *ctx)
{
    Api *api = ctx;
    atomic_fetch_sub(&api->exporting, 1);
}

static void handle_export(Api *api, sqlite3 *db, const ApiRequest *req, ApiResponse *res)
{
    Session s;
    User u;
    Settings st;
    if (!api_require_session(api, db, req, res, &s)) {
        return;
    }
    /* Uma exportação por vez no servidor, da montagem até o fim do envio
       (o contador cai em export_done): o corpo pode ter centenas de MB. */
    if (atomic_fetch_add(&api->exporting, 1) >= 1) {
        atomic_fetch_sub(&api->exporting, 1);
        respond_error(res, 503, "busy", "Servidor ocupado. Tente de novo em instantes.");
        return;
    }
    /* Leitura consistente: tudo no mesmo snapshot. */
    RepoStatus rs = db_begin_read(db) ? user_find_by_id(db, s.user_id, &u) : REPO_ERR_DB;
    if (rs == REPO_OK) {
        rs = settings_get(db, s.user_id, &st);
    }
    char *body = NULL;
    if (rs == REPO_OK) {
        cJSON *out = cJSON_CreateObject();
        cJSON *acc = cJSON_AddObjectToObject(out, "account");
        cJSON_AddStringToObject(acc, "email", u.email);
        cJSON_AddStringToObject(acc, "display_name", u.display_name);
        cJSON_AddStringToObject(acc, "created_at", u.created_at);
        cJSON_AddItemToObject(out, "settings", settings_json(&st));
        cJSON *charts = export_charts_json(db, s.user_id);
        if (charts) {
            cJSON_AddItemToObject(out, "charts", charts);
            char *head = cJSON_PrintUnformatted(out);
            body = head ? export_body(db, s.user_id, head) : NULL;
            cJSON_free(head);
        }
        cJSON_Delete(out);
    }
    db_rollback(db); /* só leitura */
    if (body == NULL) {
        atomic_fetch_sub(&api->exporting, 1);
        if (rs == REPO_NOT_FOUND) {
            respond_error(res, 401, "unauthenticated", "Entre na sua conta.");
        } else {
            respond_error(res, 500, "internal", "Erro interno.");
        }
        return;
    }
    res->release = export_done;
    res->release_ctx = api;
    snprintf(res->headers, sizeof res->headers,
             "Content-Disposition: attachment; filename=\"algedi-dados.json\"\r\n");
    res->status = 200;
    res->body = body;
}

static void handle_delete_account(Api *api, sqlite3 *db, const ApiRequest *req, ApiResponse *res)
{
    Session s;
    User u;
    cJSON *root = account_body(api, db, req, res, &s, &u);
    if (root == NULL) {
        return;
    }
    bool ok = check_password(api, db, &u, string_field(root, "password"), "password", res);
    wipe_secrets(root);
    cJSON_Delete(root);
    if (!ok) {
        return;
    }
    /* A conta e tudo dela (cascata), mais a linha do limitador de login. */
    /* A linha de cadastro fica: o limite por e-mail vale também entre
       cadastro e exclusão repetidos. */
    unsigned char klogin[32];
    auth_attempt_key(api->attempt_key, "login", u.email, klogin);
    PassCheck pc = db_begin(db) ? hash_unchanged(db, &u) : PASS_ERR;
    bool done = pc == PASS_OK && user_delete(db, u.id) == REPO_OK && attempt_clear(db, klogin) == REPO_OK &&
                db_commit(db);
    if (!done) {
        db_rollback(db);
        if (pc == PASS_CHANGED) {
            respond_error(res, 409, "conflict", "A senha foi alterada por outra sessão. Entre de novo.");
        } else {
            respond_error(res, 500, "internal", "Erro interno.");
        }
        return;
    }
    set_session_cookie(api, res, "", 0);
    respond_empty(res, 204);
}

bool api_auth_route(Api *api, const ApiRequest *req, ApiResponse *res)
{
    typedef void (*Handler)(Api *, sqlite3 *, const ApiRequest *, ApiResponse *);
    static const struct {
        const char *path;
        const char *method; /* "GET" também atende HEAD */
        Handler fn;
    } routes[] = {
        {"/api/auth/register", "POST", handle_register},
        {"/api/auth/login", "POST", handle_login},
        {"/api/auth/logout", "POST", handle_logout},
        {"/api/auth/me", "GET", handle_me},
        {"/api/account/password", "PUT", handle_password},
        {"/api/account/settings", "GET", handle_settings_get},
        {"/api/account/settings", "PUT", handle_settings_put},
        {"/api/account/export", "GET", handle_export},
        {"/api/account", "DELETE", handle_delete_account},
    };
    const char *m = strcmp(req->method, "HEAD") == 0 ? "GET" : req->method;
    for (size_t i = 0; i < sizeof routes / sizeof routes[0]; i++) {
        if (strcmp(req->path, routes[i].path) == 0 && strcmp(m, routes[i].method) == 0) {
            sqlite3 *db = take_data(api, res);
            if (db != NULL) {
                routes[i].fn(api, db, req, res);
                db_pool_give(api->data, db);
            }
            return true;
        }
    }
    return false;
}

bool api_auth_init(Api *api, const ApiOptions *o, char *err, size_t err_len)
{
    if (o->data_db == NULL || o->session_days < 1 || o->argon2_opslimit < 1 || o->argon2_memlimit_mb < 1 ||
        o->login_max_failures < 1 || o->login_window_minutes < 1) {
        snprintf(err, err_len, "api: opções de autenticação inválidas");
        return false;
    }
    if (mtx_init(&api->register_lock, mtx_plain) != thrd_success) {
        snprintf(err, err_len, "api: sem memória");
        return false;
    }
    api->auth_ready = true;
    api->params.opslimit = (unsigned long long)o->argon2_opslimit;
    api->params.memlimit = (size_t)o->argon2_memlimit_mb * 1024u * 1024u;
    api->session_days = o->session_days;
    api->login_free_failures = o->login_max_failures;
    api->login_window_sec = (int64_t)o->login_window_minutes * 60;
    api->secure_cookies = o->secure_cookies;
    api->data = db_pool_create(o->data_db, o->data_connections, db_open_for_pool, db_close);
    sqlite3 *db = NULL;
    if (api->data == NULL || db_pool_take(api->data, &db) != DB_POOL_OK) {
        snprintf(err, err_len, "api: data.db indisponível");
        return false;
    }
    RepoStatus rs = secret_get_or_create(db, "login_attempts_key", api->attempt_key);
    db_pool_give(api->data, db);
    if (rs != REPO_OK) {
        snprintf(err, err_len, "api: não foi possível ler a chave do limitador");
        return false;
    }
    /* Hash fictício com os mesmos parâmetros, para o login de e-mail
       inexistente custar o mesmo. */
    char pw[AUTH_TOKEN_TEXT];
    auth_new_token(pw);
    bool ok = auth_hash_password(&api->params, pw, api->dummy_hash);
    sodium_memzero(pw, sizeof pw);
    if (!ok) {
        snprintf(err, err_len, "api: Argon2id sem memória");
    }
    return ok;
}
