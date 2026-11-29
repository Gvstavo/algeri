#define _XOPEN_SOURCE 700 /* realpath, lstat, sigwait */

#include "http_server.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <threads.h>
#include <time.h>

#include "civetweb.h"

#define URI_MAX 1024

/* Cabeçalhos de segurança de toda resposta de arquivo (a CSP definitiva fica
   no nginx, fase 3; aqui ela já impede script e estilo inline em dev). */
static const char SECURITY_HEADERS[] =
    "X-Content-Type-Options: nosniff\r\n"
    "Referrer-Policy: same-origin\r\n"
    "X-Frame-Options: DENY\r\n"
    "Content-Security-Policy: default-src 'self'; script-src 'self'; style-src 'self'; "
    "img-src 'self' data:; object-src 'none'; base-uri 'none'; frame-ancestors 'none'; "
    "form-action 'self'\r\n";

struct HttpServer {
    struct mg_context *ctx;
    HttpApiHandler api_handler;
    void *api_user;
    bool serve_static;
    char static_root[PATH_MAX]; /* realpath de static_dir */
    char index_path[PATH_MAX];
};

static once_flag library_once = ONCE_FLAG_INIT;

static void init_library(void)
{
    mg_init_library(0);
}

/* Resposta com corpo pronto (texto ou JSON gerado aqui, nunca eco da
   requisição). Os cabeçalhos de segurança vão em todas as respostas. */
static void send_body(struct mg_connection *conn, int status, const char *type, const char *body,
                      const char *extra_headers)
{
    size_t n = strlen(body);
    char len[24];
    snprintf(len, sizeof len, "%zu", n);
    mg_response_header_start(conn, status);
    if (status != 204) { /* RFC 9110 §8.6: 204 sem Content-Length nem corpo */
        mg_response_header_add(conn, "Content-Type", type, -1);
        mg_response_header_add(conn, "Content-Length", len, -1);
    }
    mg_response_header_add(conn, "Cache-Control", "no-store", -1);
    mg_response_header_add_lines(conn, SECURITY_HEADERS);
    if (extra_headers) {
        mg_response_header_add_lines(conn, extra_headers);
    }
    mg_response_header_send(conn);
    if (status != 204 && strcmp(mg_get_request_info(conn)->request_method, "HEAD") != 0) {
        mg_write(conn, body, n);
    }
}

static void send_api_not_found(struct mg_connection *conn)
{
    send_body(conn, 404, "application/json; charset=utf-8",
              "{\"error\":{\"code\":\"not_found\",\"message\":\"Recurso não encontrado.\"}}", NULL);
}

static void send_api_internal(struct mg_connection *conn)
{
    send_body(conn, 500, "application/json; charset=utf-8",
              "{\"error\":{\"code\":\"internal\",\"message\":\"Erro interno.\"}}", NULL);
}

static void send_not_found(struct mg_connection *conn)
{
    send_body(conn, 404, "text/plain; charset=utf-8", "Não encontrado.\n", NULL);
}

/* Erros gerados pelo próprio CivetWeb (ex.: 500 "fopen(<caminho>): ...")
   trocam o corpo por um texto genérico: diagnóstico nunca vai ao cliente. */
static int on_http_error(struct mg_connection *conn, int status, const char *errmsg)
{
    (void)errmsg;
    char body[64];
    snprintf(body, sizeof body, "Erro %d.\n", status);
    send_body(conn, status, "text/plain; charset=utf-8", body, NULL);
    return 0;
}

/*
 * Caminho público aceitável: começa com '/', sem '\\', sem bytes de
 * controle, sem segmento vazio, "." ou "..", sem segmento oculto (".git").
 */
static bool uri_is_safe(const char *uri)
{
    size_t len = strlen(uri);
    if (len == 0 || len >= URI_MAX || uri[0] != '/') {
        return false;
    }
    for (const char *p = uri; *p; p++) {
        unsigned char ch = (unsigned char)*p;
        if (ch < 0x20 || ch == 0x7f || ch == '\\') {
            return false;
        }
        if (ch == '/' && (p[1] == '.' || (p[1] == '/'))) {
            return false; /* segmento oculto, "..", "." ou vazio */
        }
    }
    return true;
}

static bool last_segment_has_dot(const char *uri)
{
    const char *slash = strrchr(uri, '/');
    return strchr(slash ? slash : uri, '.') != NULL;
}

/* Resolve uri dentro da raiz; true se for arquivo regular lá dentro. */
static bool resolve_file(const HttpServer *srv, const char *uri, char out[PATH_MAX])
{
    char candidate[PATH_MAX];
    int n = snprintf(candidate, sizeof candidate, "%s%s", srv->static_root, uri);
    if (n < 0 || (size_t)n >= sizeof candidate) {
        return false;
    }
    if (realpath(candidate, out) == NULL) {
        return false;
    }
    size_t root_len = strlen(srv->static_root);
    /* Links simbólicos que saem da raiz são recusados. */
    if (strncmp(out, srv->static_root, root_len) != 0 || out[root_len] != '/') {
        return false;
    }
    struct stat st;
    return stat(out, &st) == 0 && S_ISREG(st.st_mode);
}

/*
 * O CivetWeb oferece um .gz paralelo a quem aceita gzip. Esse arquivo não
 * passa pelo resolve_file: se existir, precisa ficar dentro da raiz e ser
 * regular; senão, nada é servido.
 */
static bool gz_sibling_is_safe(const HttpServer *srv, const char *path)
{
    char gz[PATH_MAX];
    if (snprintf(gz, sizeof gz, "%s.gz", path) >= (int)sizeof gz) {
        return false;
    }
    struct stat st;
    if (lstat(gz, &st) != 0) {
        return true; /* não existe */
    }
    char real[PATH_MAX];
    size_t root_len = strlen(srv->static_root);
    return realpath(gz, real) != NULL && strncmp(real, srv->static_root, root_len) == 0 &&
           real[root_len] == '/' && stat(real, &st) == 0 && S_ISREG(st.st_mode);
}

/* Prazo total para receber o corpo (contra envio a conta-gotas). */
#define BODY_DEADLINE_SEC 10

/* Lê o corpo (até HTTP_MAX_BODY). 0: ok; -1: grande demais; -2: sem memória;
   -3: erro, prazo estourado ou corpo incompleto. */
static int read_body(struct mg_connection *conn, char **out, size_t *len)
{
    const struct mg_request_info *ri = mg_get_request_info(conn);
    *out = NULL;
    *len = 0;
    if (ri->content_length > HTTP_MAX_BODY) {
        return -1;
    }
    if (ri->content_length == 0) {
        return 0;
    }
    /* Tamanho conhecido: só o necessário; desconhecido (chunked): o máximo. */
    size_t cap = ri->content_length > 0 ? (size_t)ri->content_length : HTTP_MAX_BODY + 1;
    char *buf = malloc(cap + 1);
    if (buf == NULL) {
        return -2;
    }
    time_t start = time(NULL);
    size_t got = 0;
    int r = 0;
    while (got < cap && (r = mg_read(conn, buf + got, cap - got)) > 0) {
        got += (size_t)r;
        if (time(NULL) - start > BODY_DEADLINE_SEC) {
            r = -1;
            break;
        }
    }
    if (got > HTTP_MAX_BODY) {
        free(buf);
        return -1;
    }
    if (r < 0 || (ri->content_length > 0 && got < cap)) {
        free(buf);
        return -3;
    }
    buf[got] = '\0';
    *out = buf;
    *len = got;
    return 0;
}

/* memset que o compilador não remove. */
static void secure_zero(void *p, size_t n)
{
    volatile unsigned char *v = p;
    while (n--) {
        *v++ = 0;
    }
}

static int handle_api(const HttpServer *srv, struct mg_connection *conn, const char *path)
{
    const struct mg_request_info *ri = mg_get_request_info(conn);
    char *body;
    size_t len;
    int rb = read_body(conn, &body, &len);
    if (rb == -1) {
        send_body(conn, 413, "application/json; charset=utf-8",
                  "{\"error\":{\"code\":\"body_too_large\",\"message\":\"Corpo grande demais.\"}}",
                  "Connection: close\r\n");
        return 413;
    }
    if (rb == -3) {
        send_body(conn, 400, "application/json; charset=utf-8",
                  "{\"error\":{\"code\":\"invalid_json\",\"message\":\"Corpo incompleto.\"}}",
                  "Connection: close\r\n");
        return 400;
    }
    if (rb < 0) {
        send_api_internal(conn);
        return 500;
    }
    HttpApiRequest req = {
        .method = ri->request_method, .path = path, .query = ri->query_string,
        .content_type = mg_get_header(conn, "Content-Type"),
        .body = len ? body : NULL, .body_len = len,
        .cookie = mg_get_header(conn, "Cookie"),
        .csrf_token = mg_get_header(conn, "X-CSRF-Token"),
        .origin = mg_get_header(conn, "Origin"),
        .host = mg_get_header(conn, "Host"),
        .sec_fetch_site = mg_get_header(conn, "Sec-Fetch-Site"),
    };
    HttpApiResponse res = {0};
    srv->api_handler(srv->api_user, &req, &res);
    secure_zero(body, len); /* o corpo pode trazer senhas */
    free(body);
    int status = res.status;
    if (res.body == NULL) {
        send_api_internal(conn);
        status = 500;
    } else {
        res.headers[sizeof res.headers - 1] = '\0';
        send_body(conn, res.status, "application/json; charset=utf-8", res.body,
                  res.headers[0] ? res.headers : NULL);
        free(res.body);
    }
    if (res.release) {
        res.release(res.release_ctx);
    }
    return status;
}

static int handle_request(struct mg_connection *conn, void *data)
{
    const HttpServer *srv = data;
    const struct mg_request_info *ri = mg_get_request_info(conn);
    /* No CivetWeb 1.16, local_uri_raw já vem decodificado (%2e vira '.')
       e ainda não normalizado: assim "..", "." e segmentos ocultos são
       recusados por uri_is_safe, em vez de normalizados em silêncio. O
       teste com "%20" quebra se esse comportamento mudar. */
    const char *uri = ri->local_uri_raw ? ri->local_uri_raw : "";
    bool is_api = strncmp(uri, "/api/", 5) == 0 || strcmp(uri, "/api") == 0;

    if (is_api) {
        if (srv->api_handler) {
            return handle_api(srv, conn, uri);
        }
        send_api_not_found(conn);
        return 404;
    }
    if (strcmp(ri->request_method, "GET") != 0 && strcmp(ri->request_method, "HEAD") != 0) {
        send_body(conn, 405, "text/plain; charset=utf-8", "Método não permitido.\n",
                  "Allow: GET, HEAD\r\n");
        return 405;
    }
    if (!srv->serve_static || !uri_is_safe(uri)) {
        send_not_found(conn);
        return 404;
    }

    /* Os cabeçalhos de segurança dos arquivos vêm da opção additional_header. */
    char path[PATH_MAX];
    if (strcmp(uri, "/") != 0 && resolve_file(srv, uri, path)) {
        if (!gz_sibling_is_safe(srv, path)) {
            send_not_found(conn);
            return 404;
        }
        mg_send_mime_file2(conn, path, NULL, NULL);
        return 200;
    }
    if (strcmp(uri, "/") != 0 && last_segment_has_dot(uri)) {
        send_not_found(conn);
        return 404;
    }
    /* Rota da SPA: o roteador do front-end decide (inclusive "não encontrada"). */
    mg_send_mime_file2(conn, srv->index_path, "text/html; charset=utf-8", NULL);
    return 200;
}

HttpServer *http_server_start(const HttpServerOptions *opts, char *err, size_t err_len)
{
    if (opts == NULL || opts->host == NULL || opts->port < 1 || opts->port > 65535 ||
        (opts->serve_static && opts->static_dir == NULL)) {
        snprintf(err, err_len, "http: opções inválidas");
        return NULL;
    }
    HttpServer *srv = calloc(1, sizeof *srv);
    if (srv == NULL) {
        snprintf(err, err_len, "http: sem memória");
        return NULL;
    }
    srv->serve_static = opts->serve_static;
    srv->api_handler = opts->api_handler;
    srv->api_user = opts->api_user;
    if (opts->serve_static) {
        struct stat st;
        if (realpath(opts->static_dir, srv->static_root) == NULL ||
            snprintf(srv->index_path, sizeof srv->index_path, "%s/index.html", srv->static_root) >=
                (int)sizeof srv->index_path ||
            stat(srv->index_path, &st) != 0 || !S_ISREG(st.st_mode)) {
            snprintf(err, err_len, "http: static/index.html não encontrado em %.200s",
                     opts->static_dir);
            free(srv);
            return NULL;
        }
    }

    call_once(&library_once, init_library);
    char ports[96];
    /* IPv6 literal vai entre colchetes no CivetWeb. */
    bool v6 = strchr(opts->host, ':') != NULL;
    snprintf(ports, sizeof ports, v6 ? "[%s]:%d" : "%s:%d", opts->host, opts->port);
    char threads[12];
    snprintf(threads, sizeof threads, "%d", opts->num_threads > 0 ? opts->num_threads : 8);
    const char *options[] = {
        "listening_ports", ports,
        "num_threads", threads,
        "request_timeout_ms", "10000",
        "enable_keep_alive", "yes",
        "enable_directory_listing", "no",
        "static_file_max_age", "0",
        "extra_mime_types", ".mjs=text/javascript", /* módulos ES vendorizados (DOMPurify) */
        /* Inclusive nas respostas do próprio CivetWeb (304, erros). */
        "additional_header", SECURITY_HEADERS,
        NULL, NULL,
    };
    struct mg_callbacks callbacks;
    memset(&callbacks, 0, sizeof callbacks);
    callbacks.http_error = on_http_error;
    srv->ctx = mg_start(&callbacks, srv, options);
    if (srv->ctx == NULL) {
        snprintf(err, err_len, "http: não foi possível escutar em %.100s", ports);
        free(srv);
        return NULL;
    }
    /* Janela curta entre mg_start e o registro: requisições que caírem nela
       recebem o tratamento padrão do CivetWeb (sem arquivos: não há
       document_root). */
    mg_set_request_handler(srv->ctx, "/", handle_request, srv);
    return srv;
}

void http_server_stop(HttpServer *srv)
{
    if (srv == NULL) {
        return;
    }
    mg_stop(srv->ctx);
    free(srv);
}
