/*
 * astro_server: lê a configuração e serve o front-end (fase 6a).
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

#include "config.h"
#include "http_server.h"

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

    HttpServerOptions opts = {
        .host = cfg.host, .port = cfg.port, .serve_static = cfg.serve_static,
        .static_dir = cfg.static_dir,
    };
    HttpServer *srv = http_server_start(&opts, err, sizeof err);
    if (srv == NULL) {
        fprintf(stderr, "astro_server: %s\n", err);
        return 1;
    }
    printf("astro_server %s (%s) em http://%s:%d/\n", ALGEDI_VERSION,
           cfg.mode == APP_MODE_DEV ? "dev" : "prod", cfg.host, cfg.port);
    fflush(stdout);

    int sig = 0;
    sigwait(&stop_signals, &sig);
    printf("astro_server: encerrando\n");
    http_server_stop(srv);
    return 0;
}
