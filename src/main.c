/*
 * astro_server: lê a configuração e serve o front-end e as rotas JSON.
 * Uso: astro_server [--config ARQUIVO] [--root PASTA]
 *   --config  padrão: config/dev.ini (relativo à raiz)
 *   --root    raiz do projeto; padrão: diretório atual
 */
#define _XOPEN_SOURCE 700 /* realpath, lstat, sigwait */

#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <sys/stat.h>

#include <sodium.h>

#include "api.h"
#include "astro_core.h"
#include "config.h"
#include "db.h"
#include "http_server.h"

/* Liga o servidor HTTP (que não conhece a api) às rotas da api. */
static void api_adapter(void *user, const HttpApiRequest *req, HttpApiResponse *res)
{
    ApiRequest r = {
        .method = req->method, .path = req->path, .query = req->query,
        .content_type = req->content_type, .body = req->body, .body_len = req->body_len,
        .cookie = req->cookie, .csrf_token = req->csrf_token, .origin = req->origin,
        .host = req->host, .sec_fetch_site = req->sec_fetch_site,
    };
    ApiResponse out;
    api_handle(user, &r, &out);
    res->status = out.status;
    res->body = out.body; /* malloc: o servidor libera */
    res->release = out.release;
    res->release_ctx = out.release_ctx;
    _Static_assert(sizeof res->headers == sizeof out.headers, "tamanhos dos cabeçalhos");
    memcpy(res->headers, out.headers, sizeof res->headers);
}

static int usage(void)
{
    fprintf(stderr, "Uso: astro_server [--config ARQUIVO] [--root PASTA]\n");
    return 2;
}

int main(int argc, char **argv)
{
    const char *config_arg = "config/dev.ini";
    const char *root_arg = ".";
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--config") == 0 && i + 1 < argc) {
            config_arg = argv[++i];
        } else if (strcmp(argv[i], "--root") == 0 && i + 1 < argc) {
            root_arg = argv[++i];
        } else {
            return usage();
        }
    }

    char root[PATH_MAX];
    if (realpath(root_arg, root) == NULL) {
        fprintf(stderr, "astro_server: raiz inválida: %s\n", root_arg);
        return 1;
    }
    char config_path[PATH_MAX];
    if (config_arg[0] == '/') {
        snprintf(config_path, sizeof config_path, "%s", config_arg);
    } else if (snprintf(config_path, sizeof config_path, "%s/%s", root, config_arg) >=
               (int)sizeof config_path) {
        fprintf(stderr, "astro_server: caminho da configuração longo demais\n");
        return 1;
    }

    AppConfig cfg;
    char err[512];
    if (!config_load(config_path, root, &cfg, err, sizeof err)) {
        fprintf(stderr, "astro_server: %s\n", err);
        return 1;
    }

    /* SIGINT/SIGTERM bloqueados antes de criar as threads do CivetWeb (que
       herdam a máscara) e esperados com sigwait na thread principal. */
    sigset_t stop_signals;
    sigemptyset(&stop_signals);
    sigaddset(&stop_signals, SIGINT);
    sigaddset(&stop_signals, SIGTERM);
    pthread_sigmask(SIG_BLOCK, &stop_signals, NULL);
    signal(SIGPIPE, SIG_IGN);

    if (sodium_init() < 0) {
        fprintf(stderr, "astro_server: libsodium não inicializou\n");
        return 1;
    }
    /* Arquivos criados pelo servidor (data.db, -wal, -shm) só para o dono:
       guardam e-mails, hashes e dados de nascimento. */
    umask(077);
    /* data.db: cria ou migra na partida, antes de aceitar conexões. */
    sqlite3 *data = db_open(cfg.data_db, err, sizeof err);
    if (data == NULL || !db_migrate(data, err, sizeof err)) {
        fprintf(stderr, "astro_server: data.db: %s\n", err);
        db_close(data);
        return 1;
    }
    db_close(data);

    char astro_err[ASTRO_ERR_LEN] = "";
    if (astro_init(cfg.ephe, astro_err, sizeof astro_err) != ASTRO_OK) {
        fprintf(stderr, "astro_server: efemérides: %s\n", astro_err);
        return 1;
    }
    enum { THREADS = 8 };
    ApiOptions api_opts = {
        .zoneinfo_dir = cfg.zoneinfo, .geo_db = cfg.geo_db, .source_url = cfg.source_url,
        .max_pending_compute = THREADS - 2, .geo_connections = THREADS,
        .data_db = cfg.data_db, .data_connections = THREADS, .session_days = cfg.session_days,
        .argon2_opslimit = cfg.argon2_opslimit, .argon2_memlimit_mb = cfg.argon2_memlimit_mb,
        .login_max_failures = cfg.login_max_failures, .login_window_minutes = cfg.login_window_minutes,
        .secure_cookies = cfg.mode == APP_MODE_PROD,
    };
    Api *api = api_create(&api_opts, err, sizeof err);
    if (api == NULL) {
        fprintf(stderr, "astro_server: %s\n", err);
        astro_shutdown();
        return 1;
    }

    HttpServerOptions opts = {
        .host = cfg.host, .port = cfg.port, .serve_static = cfg.serve_static,
        .static_dir = cfg.static_dir, .num_threads = THREADS,
        .api_handler = api_adapter, .api_user = api,
    };
    HttpServer *srv = http_server_start(&opts, err, sizeof err);
    if (srv == NULL) {
        fprintf(stderr, "astro_server: %s\n", err);
        api_destroy(api);
        astro_shutdown();
        return 1;
    }
    printf("astro_server %s (%s) em http://%s:%d/\n", ALGEDI_VERSION,
           cfg.mode == APP_MODE_DEV ? "dev" : "prod", cfg.host, cfg.port);
    fflush(stdout);

    int sig = 0;
    sigwait(&stop_signals, &sig);
    printf("astro_server: encerrando\n");
    http_server_stop(srv);
    api_destroy(api);
    astro_shutdown();
    return 0;
}
