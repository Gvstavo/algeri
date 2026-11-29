/*
 * api: rotas JSON de docs/api.md (fase 6b: compute, geo, time, meta).
 * Não conhece o CivetWeb: recebe a requisição já lida e devolve status e
 * corpo JSON. Erros internos vão para o stderr, nunca para o cliente.
 */
#ifndef ALGEDI_API_H
#define ALGEDI_API_H

#include <stdbool.h>
#include <stddef.h>

typedef struct Api Api;

typedef struct {
    const char *zoneinfo_dir; /* absoluto */
    const char *geo_db;       /* absoluto */
    const char *source_url;   /* "" se ainda não há */
    int max_pending_compute;  /* cálculos simultâneos; acima: 503 busy. Menor que
                                 as threads do servidor, para sobrar thread para
                                 geo, meta e estáticos */
    int geo_connections;      /* conexões só leitura no pool (≥ threads do servidor) */
    const char *data_db;      /* absoluto; já migrado */
    int data_connections;     /* = threads do servidor */
    int session_days;
    int argon2_opslimit;
    int argon2_memlimit_mb;
    int login_max_failures;   /* falhas livres antes da espera crescente */
    int login_window_minutes; /* falhas mais antigas que isso são esquecidas */
    bool secure_cookies;      /* prod: cookie __Host- com Secure */
} ApiOptions;

typedef struct {
    const char *method;       /* "GET", "POST"... */
    const char *path;         /* decodificado, sem query */
    const char *query;        /* bruto (percent-encoded) ou NULL */
    const char *content_type; /* ou NULL */
    const char *body;         /* ou NULL */
    size_t body_len;
    const char *cookie;         /* cabeçalhos (ou NULL) */
    const char *csrf_token;
    const char *origin;
    const char *host;
    const char *sec_fetch_site;
} ApiRequest;

#define API_HEADERS_MAX 512

typedef struct {
    int status;
    char *body; /* JSON alocado com malloc ("" em 204): liberar com api_response_free ou free */
    char headers[API_HEADERS_MAX]; /* linhas extras de cabeçalho ("Set-Cookie: ...\r\n") ou "" */
    /* Chamado (se não NULL) depois que o corpo foi enviado e liberado. */
    void (*release)(void *ctx);
    void *release_ctx;
} ApiResponse;

/* As efemérides (astro_init) precisam estar inicializadas antes. */
Api *api_create(const ApiOptions *opts, char *err, size_t err_len);
void api_destroy(Api *api);

void api_handle(Api *api, const ApiRequest *req, ApiResponse *res);
void api_response_free(ApiResponse *res);

#endif /* ALGEDI_API_H */
