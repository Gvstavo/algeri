/* Partes da api compartilhadas entre api.c (rotas abertas) e api_auth.c. */
#ifndef ALGEDI_API_INTERNAL_H
#define ALGEDI_API_INTERNAL_H

#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <threads.h>

#include "api.h"
#include "auth.h"
#include "auth_repo.h"
#include "cJSON.h"
#include "db.h"
#include "tz_resolve.h"

struct Api {
    TzContext tz;
    char geo_db[TZ_DIR_MAX];
    char source_url[512];
    char geo_import_date[16];
    int max_pending;
    atomic_int pending;
    DbPool *geo;  /* conexões só leitura; um slot por thread do servidor */
    DbPool *data; /* data.db; um slot por thread do servidor */
    /* Autenticação. */
    AuthParams params;
    int login_free_failures;
    int64_t login_window_sec;
    atomic_int hashing; /* Argon2 em andamento (teto: max_pending) */
    int session_days;
    bool secure_cookies;
    unsigned char attempt_key[AUTH_KEY_BYTES];
    char dummy_hash[AUTH_HASH_MAX]; /* para igualar o tempo quando o e-mail não existe */
    mtx_t register_lock;            /* janela do limite global de cadastros */
    int64_t register_window;
    int register_count;
    bool auth_ready; /* register_lock inicializado */
};

/* Respostas. respond assume o JSON (e o libera). */
void respond(ApiResponse *res, int status, cJSON *json);
cJSON *error_object(const char *code, const char *message, cJSON **inner);
void respond_error(ApiResponse *res, int status, const char *code, const char *message);
void respond_field(ApiResponse *res, const char *field, const char *message);
void respond_empty(ApiResponse *res, int status);
bool is_json(const char *content_type);

/* Rotas de /api/auth (api_auth.c). true se a rota existe e foi atendida. */
bool api_auth_route(Api *api, const ApiRequest *req, ApiResponse *res);
/* Configura a autenticação (chave do limitador, hash fictício). */
bool api_auth_init(Api *api, const ApiOptions *o, char *err, size_t err_len);

/*
 * Sessão da requisição, para as rotas com login (7c+). Responde 401 sem
 * sessão válida e 403 csrf_failed em método de escrita sem o X-CSRF-Token
 * certo. true: sessão em *out e a requisição pode seguir.
 */
bool api_require_session(Api *api, sqlite3 *db, const ApiRequest *req, ApiResponse *res, Session *out);

#endif /* ALGEDI_API_INTERNAL_H */
