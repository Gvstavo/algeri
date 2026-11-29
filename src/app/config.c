#include "config.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ini.h"

typedef struct {
    AppConfig *cfg;
    const char *root;
    char *err;
    size_t err_len;
    bool failed;
    unsigned seen; /* bits das chaves obrigatórias lidas */
} Ctx;

static int fail(Ctx *c, const char *section, const char *key, const char *why)
{
    if (!c->failed) {
        snprintf(c->err, c->err_len, "[%.32s] %.32s: %s", section, key, why);
        c->failed = true;
    }
    return 0; /* o inih continua lendo; só o primeiro erro é guardado */
}

static bool parse_int(const char *v, int min, int max, int *out)
{
    char *end;
    errno = 0;
    long n = strtol(v, &end, 10);
    if (errno != 0 || end == v || *end != '\0' || n < min || n > max) {
        return false;
    }
    *out = (int)n;
    return true;
}

static bool parse_bool(const char *v, bool *out)
{
    if (strcmp(v, "true") == 0) {
        *out = true;
    } else if (strcmp(v, "false") == 0) {
        *out = false;
    } else {
        return false;
    }
    return true;
}

static bool copy(char *dst, size_t len, const char *v)
{
    size_t n = strlen(v);
    if (n == 0 || n >= len) {
        return false;
    }
    memcpy(dst, v, n + 1);
    return true;
}

/* Raiz + valor, se relativo. Recusa ".." para o caminho ficar previsível. */
static bool join_path(char *dst, const char *root, const char *v)
{
    if (v[0] == '\0' || strstr(v, "..") != NULL) {
        return false;
    }
    int n = v[0] == '/' ? snprintf(dst, CONFIG_PATH_MAX, "%s", v)
                        : snprintf(dst, CONFIG_PATH_MAX, "%s/%s", root, v);
    return n > 0 && n < CONFIG_PATH_MAX;
}

static bool host_is_valid(const char *v)
{
    for (const char *p = v; *p; p++) {
        bool ok = (*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'z') ||
                  (*p >= 'A' && *p <= 'Z') || *p == '.' || *p == '-' || *p == ':';
        if (!ok) {
            return false;
        }
    }
    return v[0] != '\0';
}

enum {
    K_MODE, K_HOST, K_PORT, K_SERVE_STATIC, K_EPHE, K_ZONEINFO, K_STATIC, K_DATA_DB, K_GEO_DB,
    K_SESSION, K_OPS, K_MEM, K_FAILS, K_WINDOW, K_LOG, K_SOURCE, K_COUNT
};

static int handler(void *user, const char *section, const char *key, const char *v)
{
    Ctx *c = user;
    AppConfig *g = c->cfg;
    int k = -1;
    bool ok = false;

#define IS(s, n) (strcmp(section, s) == 0 && strcmp(key, n) == 0)
    if (IS("server", "mode")) {
        k = K_MODE;
        ok = strcmp(v, "dev") == 0 || strcmp(v, "prod") == 0;
        g->mode = strcmp(v, "prod") == 0 ? APP_MODE_PROD : APP_MODE_DEV;
    } else if (IS("server", "host")) {
        k = K_HOST;
        ok = host_is_valid(v) && copy(g->host, sizeof g->host, v);
    } else if (IS("server", "port")) {
        k = K_PORT;
        ok = parse_int(v, 1, 65535, &g->port);
    } else if (IS("server", "serve_static")) {
        k = K_SERVE_STATIC;
        ok = parse_bool(v, &g->serve_static);
    } else if (IS("paths", "ephe")) {
        k = K_EPHE;
        ok = join_path(g->ephe, c->root, v);
    } else if (IS("paths", "zoneinfo")) {
        k = K_ZONEINFO;
        ok = join_path(g->zoneinfo, c->root, v);
    } else if (IS("paths", "static")) {
        k = K_STATIC;
        ok = join_path(g->static_dir, c->root, v);
    } else if (IS("paths", "data_db")) {
        k = K_DATA_DB;
        ok = join_path(g->data_db, c->root, v);
    } else if (IS("paths", "geo_db")) {
        k = K_GEO_DB;
        ok = join_path(g->geo_db, c->root, v);
    } else if (IS("auth", "session_days")) {
        k = K_SESSION;
        ok = parse_int(v, 1, 365, &g->session_days);
    } else if (IS("auth", "argon2_opslimit")) {
        k = K_OPS;
        ok = parse_int(v, 1, 20, &g->argon2_opslimit);
    } else if (IS("auth", "argon2_memlimit_mb")) {
        k = K_MEM;
        ok = parse_int(v, 8, 4096, &g->argon2_memlimit_mb);
    } else if (IS("auth", "login_max_failures")) {
        k = K_FAILS;
        ok = parse_int(v, 1, 1000, &g->login_max_failures);
    } else if (IS("auth", "login_window_minutes")) {
        k = K_WINDOW;
        ok = parse_int(v, 1, 1440, &g->login_window_minutes);
    } else if (IS("log", "level")) {
        k = K_LOG;
        ok = (strcmp(v, "debug") == 0 || strcmp(v, "info") == 0 || strcmp(v, "warn") == 0 ||
              strcmp(v, "error") == 0) &&
             copy(g->log_level, sizeof g->log_level, v);
    } else if (IS("meta", "source_url")) {
        k = K_SOURCE;
        if (strcmp(v, "TODO") == 0) {
            g->source_url[0] = '\0';
            ok = true;
        } else {
            ok = strncmp(v, "https://", 8) == 0 && copy(g->source_url, sizeof g->source_url, v);
        }
    }
#undef IS

    if (k < 0) {
        return fail(c, section, key, "chave desconhecida");
    }
    if (!ok) {
        return fail(c, section, key, "valor inválido");
    }
    c->seen |= 1u << k;
    return 1;
}

bool config_load(const char *path, const char *root, AppConfig *out, char *err, size_t err_len)
{
    char dummy[1];
    if (err == NULL || err_len == 0) {
        err = dummy;
        err_len = sizeof dummy;
    }
    err[0] = '\0';
    if (path == NULL || root == NULL || root[0] != '/' || out == NULL) {
        snprintf(err, err_len, "config: argumentos inválidos (raiz precisa ser absoluta)");
        return false;
    }
    memset(out, 0, sizeof *out);
    Ctx c = {.cfg = out, .root = root, .err = err, .err_len = err_len};
    int rc = ini_parse(path, handler, &c);
    if (rc < 0) {
        snprintf(err, err_len, "config: não foi possível abrir %.200s", path);
    } else if (rc > 0 && !c.failed) {
        snprintf(err, err_len, "config: erro de sintaxe na linha %d", rc);
    } else if (rc == 0 && c.seen != (1u << K_COUNT) - 1) {
        snprintf(err, err_len, "config: faltam chaves obrigatórias (veja config/dev.ini)");
        rc = 1;
    }
    if (rc == 0 && out->mode == APP_MODE_PROD && strcmp(out->host, "127.0.0.1") != 0 &&
        strcmp(out->host, "::1") != 0 && strcmp(out->host, "localhost") != 0) {
        /* Em prod o servidor C fica atrás do nginx (limite por IP, TLS). */
        snprintf(err, err_len, "[server] host: em prod, só 127.0.0.1, ::1 ou localhost");
        rc = 1;
    }
    if (rc != 0) {
        memset(out, 0, sizeof *out);
        return false;
    }
    return true;
}
