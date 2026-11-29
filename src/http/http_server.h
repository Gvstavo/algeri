/*
 * http_server: servidor HTTP (CivetWeb). Nenhum tipo ou header do CivetWeb
 * sai de src/http/ (decisão 0001).
 *
 * Fase 6a: arquivos estáticos e fallback da SPA. Fora de /api, um caminho
 * sem arquivo correspondente e sem extensão devolve o index.html; com
 * extensão (".js", ".png"...), 404. Em /api, 404 JSON até a fase 6b.
 */
#ifndef ALGEDI_HTTP_SERVER_H
#define ALGEDI_HTTP_SERVER_H

#include <stdbool.h>
#include <stddef.h>

typedef struct HttpServer HttpServer;

typedef struct {
    const char *host;        /* endereço de escuta (ex.: 127.0.0.1) */
    int port;                /* 1..65535 */
    bool serve_static;       /* false em prod (o nginx serve static/) */
    const char *static_dir;  /* absoluto; obrigatório se serve_static */
    int num_threads;         /* 0 = padrão (8) */
} HttpServerOptions;

/* Inicia o servidor. NULL em falha (err: diagnóstico para o operador). */
HttpServer *http_server_start(const HttpServerOptions *opts, char *err, size_t err_len);
void http_server_stop(HttpServer *srv);

#endif /* ALGEDI_HTTP_SERVER_H */
