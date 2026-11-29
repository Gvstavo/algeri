/*
 * api: rotas JSON de docs/api.md (fase 6b: compute, geo, time, meta).
 * Não conhece o CivetWeb: recebe a requisição já lida e devolve status e
 * corpo JSON. Erros internos vão para o stderr, nunca para o cliente.
 */
#ifndef ALGEDI_API_H
#define ALGEDI_API_H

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
} ApiOptions;

typedef struct {
    const char *method;       /* "GET", "POST"... */
    const char *path;         /* decodificado, sem query */
    const char *query;        /* bruto (percent-encoded) ou NULL */
    const char *content_type; /* ou NULL */
    const char *body;         /* ou NULL */
    size_t body_len;
} ApiRequest;

typedef struct {
    int status;
    char *body; /* JSON alocado com malloc: liberar com api_response_free ou free */
} ApiResponse;

/* As efemérides (astro_init) precisam estar inicializadas antes. */
Api *api_create(const ApiOptions *opts, char *err, size_t err_len);
void api_destroy(Api *api);

void api_handle(Api *api, const ApiRequest *req, ApiResponse *res);
void api_response_free(ApiResponse *res);

#endif /* ALGEDI_API_H */
