/*
 * http_server: servidor HTTP (CivetWeb). Nenhum tipo ou header do CivetWeb
 * sai de src/http/ (decisão 0001).
 *
 * Arquivos estáticos e fallback da SPA: fora de /api, um caminho sem
 * arquivo correspondente e sem extensão devolve o index.html; com extensão
 * (".js", ".png"...), 404. Em /api, a requisição (corpo até
 * HTTP_MAX_BODY bytes) vai para o api_handler.
 */
#ifndef ALGEDI_HTTP_SERVER_H
#define ALGEDI_HTTP_SERVER_H

#include <stdbool.h>
#include <stddef.h>

typedef struct HttpServer HttpServer;

#define HTTP_MAX_BODY (64 * 1024)

typedef struct {
    const char *method;
    const char *path;         /* decodificado, sem query */
    const char *query;        /* bruto ou NULL */
    const char *content_type; /* ou NULL */
    const char *body;         /* ou NULL */
    size_t body_len;
    const char *cookie;         /* cabeçalho Cookie ou NULL */
    const char *csrf_token;     /* cabeçalho X-CSRF-Token ou NULL */
    const char *origin;         /* cabeçalho Origin ou NULL */
    const char *host;           /* cabeçalho Host ou NULL */
    const char *sec_fetch_site; /* cabeçalho Sec-Fetch-Site ou NULL */
} HttpApiRequest;

#define HTTP_API_HEADERS_MAX 512

typedef struct {
    int status;
    char *body; /* JSON alocado com malloc ("" em 204); o servidor libera */
    char headers[HTTP_API_HEADERS_MAX]; /* linhas extras ("Set-Cookie: ...\r\n") ou "" */
    void (*release)(void *ctx); /* chamado depois de enviar e liberar o corpo, se não NULL */
    void *release_ctx;
} HttpApiResponse;

typedef void (*HttpApiHandler)(void *user, const HttpApiRequest *req, HttpApiResponse *res);

typedef struct {
    const char *host;        /* endereço de escuta (ex.: 127.0.0.1) */
    int port;                /* 1..65535 */
    bool serve_static;       /* false em prod (o nginx serve static/) */
    const char *static_dir;  /* absoluto; obrigatório se serve_static */
    int num_threads;         /* 0 = padrão (8) */
    HttpApiHandler api_handler; /* NULL: /api responde 404 */
    void *api_user;
} HttpServerOptions;

/* Inicia o servidor. NULL em falha (err: diagnóstico para o operador). */
HttpServer *http_server_start(const HttpServerOptions *opts, char *err, size_t err_len);
void http_server_stop(HttpServer *srv);

#endif /* ALGEDI_HTTP_SERVER_H */
