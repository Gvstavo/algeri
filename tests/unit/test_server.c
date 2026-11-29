/* Testes da configuração (.ini) e do servidor HTTP (estáticos e SPA). */
#define _POSIX_C_SOURCE 200809L

#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include "config.h"
#include "http_server.h"
#include "unity.h"

#define TMP ALGEDI_TEST_TMP "/server_test"

static HttpServer *srv;
static int port;

/* Handler de teste: ecoa o método, o caminho e o tamanho do corpo. */
static void echo_api(void *user, const HttpApiRequest *req, HttpApiResponse *res)
{
    (void)user;
    char buf[256];
    snprintf(buf, sizeof buf, "{\"m\":\"%s\",\"p\":\"%s\",\"n\":%zu}", req->method, req->path,
             req->body_len);
    res->status = 201;
    res->body = strdup(buf);
}

/* Envia uma requisição crua e devolve o status. */
static int raw_request(const char *raw, char *resp, size_t resp_len)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in addr = {.sin_family = AF_INET, .sin_port = htons((uint16_t)port)};
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    TEST_ASSERT_EQUAL_INT(0, connect(fd, (struct sockaddr *)&addr, sizeof addr));
    size_t len = strlen(raw);
    TEST_ASSERT_EQUAL_INT((int)len, (int)write(fd, raw, len));
    size_t got = 0;
    ssize_t r;
    while (got < resp_len - 1 && (r = read(fd, resp + got, resp_len - 1 - got)) > 0) {
        got += (size_t)r;
    }
    resp[got] = '\0';
    close(fd);
    int status = 0;
    sscanf(resp, "HTTP/1.%*d %d", &status);
    return status;
}

void setUp(void) {}
void tearDown(void) {}

static void write_file(const char *path, const char *text)
{
    FILE *f = fopen(path, "w");
    TEST_ASSERT_NOT_NULL(f);
    fputs(text, f);
    fclose(f);
}

/* GET/método qualquer com HTTP/1.0; devolve o status e o corpo em body. */
static int request(const char *method, const char *uri, char *body, size_t body_len)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in addr = {.sin_family = AF_INET, .sin_port = htons((uint16_t)port)};
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    TEST_ASSERT_EQUAL_INT(0, connect(fd, (struct sockaddr *)&addr, sizeof addr));
    char req[2048];
    int n = snprintf(req, sizeof req, "%s %s HTTP/1.0\r\nHost: localhost\r\n\r\n", method, uri);
    TEST_ASSERT_EQUAL_INT(n, (int)write(fd, req, (size_t)n));
    static char buf[65536];
    size_t got = 0;
    ssize_t r;
    while (got < sizeof buf - 1 && (r = read(fd, buf + got, sizeof buf - 1 - got)) > 0) {
        got += (size_t)r;
    }
    buf[got] = '\0';
    close(fd);
    int status = 0;
    sscanf(buf, "HTTP/1.%*d %d", &status);
    const char *sep = strstr(buf, "\r\n\r\n");
    snprintf(body, body_len, "%s", sep ? sep + 4 : "");
    if (strstr(buf, "X-Content-Type-Options: nosniff") == NULL && status != 0) {
        TEST_FAIL_MESSAGE("resposta sem nosniff");
    }
    return status;
}

static void test_config_dev_ini(void)
{
    AppConfig c;
    char err[256];
    TEST_ASSERT_TRUE_MESSAGE(
        config_load(ALGEDI_TEST_ROOT "/config/dev.ini", ALGEDI_TEST_ROOT, &c, err, sizeof err), err);
    TEST_ASSERT_EQUAL_INT(APP_MODE_DEV, c.mode);
    TEST_ASSERT_EQUAL_STRING("127.0.0.1", c.host);
    TEST_ASSERT_EQUAL_INT(8080, c.port);
    TEST_ASSERT_TRUE(c.serve_static);
    TEST_ASSERT_EQUAL_STRING(ALGEDI_TEST_ROOT "/static", c.static_dir);
    TEST_ASSERT_EQUAL_STRING(ALGEDI_TEST_ROOT "/data/geo.db", c.geo_db);
    TEST_ASSERT_EQUAL_STRING("", c.source_url); /* TODO */
    TEST_ASSERT_EQUAL_INT(64, c.argon2_memlimit_mb);
}

static void test_config_errors(void)
{
    AppConfig c;
    char err[256];
    const char *path = TMP "/bad.ini";
    static const char base[] =
        "[server]\nmode=dev\nhost=127.0.0.1\nport=8080\nserve_static=true\n"
        "[paths]\nephe=ephe\nzoneinfo=zoneinfo\nstatic=static\ndata_db=data/data.db\ngeo_db=data/geo.db\n"
        "[auth]\nsession_days=30\nargon2_opslimit=3\nargon2_memlimit_mb=64\nlogin_max_failures=10\n"
        "login_window_minutes=15\n[log]\nlevel=info\n[meta]\nsource_url=TODO\n";
    write_file(path, base);
    TEST_ASSERT_TRUE_MESSAGE(config_load(path, "/srv/algedi", &c, err, sizeof err), err);
    TEST_ASSERT_EQUAL_STRING("/srv/algedi/ephe", c.ephe);

    const struct { const char *extra; const char *expect; } cases[] = {
        {"[server]\nport=0\n", "port"},
        {"[server]\nport=80a\n", "port"},
        {"[server]\nmode=staging\n", "mode"},
        {"[server]\nhost=a b\n", "host"},
        {"[server]\nprot=1\n", "desconhecida"},
        {"[paths]\nstatic=../etc\n", "static"},
        {"[meta]\nsource_url=http://x\n", "source_url"},
        {"[auth]\nargon2_memlimit_mb=1\n", "argon2"},
        {"[server]\nmode=prod\nhost=0.0.0.0\n", "prod"},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        char text[2048];
        snprintf(text, sizeof text, "%s%s", base, cases[i].extra);
        write_file(path, text);
        TEST_ASSERT_FALSE(config_load(path, "/srv/algedi", &c, err, sizeof err));
        TEST_ASSERT_NOT_NULL_MESSAGE(strstr(err, cases[i].expect), err);
    }
    write_file(path, "[server]\nmode=dev\n");
    TEST_ASSERT_FALSE(config_load(path, "/srv/algedi", &c, err, sizeof err));
    TEST_ASSERT_FALSE(config_load(TMP "/missing.ini", "/srv/algedi", &c, err, sizeof err));
    TEST_ASSERT_FALSE(config_load(path, "relative", &c, err, sizeof err));
}

static void test_static_and_spa(void)
{
    char body[4096];
    TEST_ASSERT_EQUAL_INT(200, request("GET", "/", body, sizeof body));
    TEST_ASSERT_NOT_NULL(strstr(body, "SPA-INDEX"));
    TEST_ASSERT_EQUAL_INT(200, request("GET", "/js/app.js", body, sizeof body));
    TEST_ASSERT_NOT_NULL(strstr(body, "APP-JS"));
    /* Rotas da SPA devolvem o index.html. */
    TEST_ASSERT_EQUAL_INT(200, request("GET", "/mapas/01JDZ7Q2W8", body, sizeof body));
    TEST_ASSERT_NOT_NULL(strstr(body, "SPA-INDEX"));
    TEST_ASSERT_EQUAL_INT(200, request("HEAD", "/mapa", body, sizeof body));
    /* Caminho percent-encoded é decodificado antes de resolver. */
    TEST_ASSERT_EQUAL_INT(200, request("GET", "/js/com%20espa%C3%A7o.js", body, sizeof body));
    TEST_ASSERT_NOT_NULL(strstr(body, "SPACE-JS"));
    /* Arquivo inexistente com extensão: 404, não o index. */
    TEST_ASSERT_EQUAL_INT(404, request("GET", "/js/missing.js", body, sizeof body));
    TEST_ASSERT_NULL(strstr(body, "SPA-INDEX"));
}

static void test_api_and_methods(void)
{
    char body[4096];
    TEST_ASSERT_EQUAL_INT(201, request("GET", "/api/meta", body, sizeof body));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"p\":\"/api/meta\""));
    char resp[4096];
    TEST_ASSERT_EQUAL_INT(201, raw_request("POST /api/charts/compute HTTP/1.0\r\nContent-Type: "
                                           "application/json\r\nContent-Length: 2\r\n\r\n{}",
                                           resp, sizeof resp));
    TEST_ASSERT_NOT_NULL(strstr(resp, "\"n\":2"));
    TEST_ASSERT_EQUAL_INT(413, raw_request("POST /api/charts/compute HTTP/1.0\r\nContent-Length: "
                                           "70000\r\n\r\n{}", resp, sizeof resp));
    TEST_ASSERT_NOT_NULL(strstr(resp, "body_too_large"));
    TEST_ASSERT_EQUAL_INT(405, request("POST", "/", body, sizeof body));
    TEST_ASSERT_EQUAL_INT(405, request("DELETE", "/js/app.js", body, sizeof body));
}

static void test_traversal_and_hidden(void)
{
    char body[4096];
    const char *bad[] = {
        "/../bad.ini", "/%2e%2e/bad.ini", "/js/../../bad.ini", "/js/%2e%2e/%2e%2e/bad.ini",
        "/.secret", "/js/.hidden.js", "/outside.ini", "/js//app.js", "/js/app.js%00.png",
        "/%5c..%5cbad.ini",
    };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        int status = request("GET", bad[i], body, sizeof body);
        TEST_ASSERT_NULL_MESSAGE(strstr(body, "SECRET"), bad[i]);
        TEST_ASSERT_NULL_MESSAGE(strstr(body, "[server]"), bad[i]);
        /* "%00" corta o caminho decodificado em "/js/app.js": servir o próprio
           app.js é inofensivo; o que importa é nunca sair da raiz. */
        bool harmless = status == 200 && (strstr(body, "SPA-INDEX") || strstr(body, "APP-JS"));
        TEST_ASSERT_TRUE_MESSAGE(status == 404 || status == 400 || harmless, bad[i]);
    }
}

static void test_start_errors(void)
{
    char err[256];
    HttpServerOptions o = {.host = "127.0.0.1", .port = port, .serve_static = true,
                           .static_dir = TMP "/static"};
    TEST_ASSERT_NULL(http_server_start(&o, err, sizeof err)); /* porta em uso */
    o.port = port + 1;
    o.static_dir = TMP; /* sem index.html */
    TEST_ASSERT_NULL(http_server_start(&o, err, sizeof err));
    TEST_ASSERT_NULL(http_server_start(NULL, err, sizeof err));
}

int main(void)
{
    mkdir(TMP, 0700);
    mkdir(TMP "/static", 0700);
    mkdir(TMP "/static/js", 0700);
    write_file(TMP "/static/index.html", "<!doctype html><p>SPA-INDEX</p>\n");
    write_file(TMP "/static/js/app.js", "// APP-JS\n");
    write_file(TMP "/static/js/com espaço.js", "// SPACE-JS\n");
    write_file(TMP "/static/.secret", "SECRET\n");
    write_file(TMP "/static/js/.hidden.js", "SECRET\n");
    write_file(TMP "/secret.txt", "SECRET\n");
    unlink(TMP "/static/outside.ini");
    TEST_ASSERT_EQUAL_INT(0, symlink(TMP "/secret.txt", TMP "/static/outside.ini"));

    char err[256];
    HttpServerOptions o = {.host = "127.0.0.1", .serve_static = true, .static_dir = TMP "/static",
                           .num_threads = 2, .api_handler = echo_api};
    for (int attempt = 0; attempt < 20 && srv == NULL; attempt++) {
        port = 20000 + (int)((getpid() * 7 + attempt * 131) % 20000);
        o.port = port;
        srv = http_server_start(&o, err, sizeof err);
    }
    if (srv == NULL) {
        fprintf(stderr, "%s\n", err);
        return 1;
    }

    UNITY_BEGIN();
    RUN_TEST(test_config_dev_ini);
    RUN_TEST(test_config_errors);
    RUN_TEST(test_static_and_spa);
    RUN_TEST(test_api_and_methods);
    RUN_TEST(test_traversal_and_hidden);
    RUN_TEST(test_start_errors);
    int rc = UNITY_END();
    http_server_stop(srv);
    return rc;
}
