/* Testes das rotas JSON (src/api), chamadas diretamente, sem HTTP. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "api.h"
#include "astro_core.h"
#include "db.h"
#include <sodium.h>
#include <unistd.h>
#include "cJSON.h"
#include "geonames_import.h"
#include "unity.h"

#define GEO_DB ALGEDI_TEST_TMP "/api_test_geo.db"
#define DATA_DB ALGEDI_TEST_TMP "/api_test_data.db"

static Api *api;

void setUp(void) {}
void tearDown(void) {}

typedef struct {
    int status;
    cJSON *json;
} Res;

static ApiResponse last; /* cabeçalhos da última resposta */

static Res call_full(const ApiRequest *req)
{
    api_handle(api, req, &last);
    Res r = {.status = last.status, .json = last.body[0] ? cJSON_Parse(last.body) : cJSON_CreateObject()};
    TEST_ASSERT_NOT_NULL_MESSAGE(r.json, last.body);
    api_response_free(&last);
    return r;
}

static Res call(const char *method, const char *path, const char *query, const char *body)
{
    ApiRequest req = {.method = method, .path = path, .query = query,
                      .content_type = body ? "application/json" : NULL,
                      .body = body, .body_len = body ? strlen(body) : 0};
    return call_full(&req);
}

/* Requisição com cookie e CSRF (NULL para omitir). */
static Res call_auth(const char *method, const char *path, const char *body, const char *cookie,
                     const char *csrf)
{
    ApiRequest req = {.method = method, .path = path, .content_type = body ? "application/json" : NULL,
                      .body = body, .body_len = body ? strlen(body) : 0, .cookie = cookie,
                      .csrf_token = csrf, .host = "localhost:8080", .origin = "http://localhost:8080"};
    return call_full(&req);
}

/* Extrai "algedi_session=..." do Set-Cookie da última resposta. */
static void session_cookie(char *out, size_t len)
{
    const char *p = strstr(last.headers, "algedi_session=");
    TEST_ASSERT_NOT_NULL_MESSAGE(p, last.headers);
    size_t n = strcspn(p, ";");
    snprintf(out, len, "%.*s", (int)n, p);
}

static const char *str_of(const Res *r, const char *key)
{
    const cJSON *v = cJSON_GetObjectItem(r->json, key);
    return cJSON_IsString(v) ? v->valuestring : "";
}

static const char *error_code(const Res *r)
{
    const cJSON *e = cJSON_GetObjectItem(r->json, "error");
    const cJSON *c = cJSON_GetObjectItem(e, "code");
    return cJSON_IsString(c) ? c->valuestring : "";
}

static const char *error_field(const Res *r)
{
    const cJSON *f = cJSON_GetObjectItem(cJSON_GetObjectItem(r->json, "error"), "field");
    return cJSON_IsString(f) ? f->valuestring : "";
}

static cJSON *load_json(const char *path)
{
    FILE *f = fopen(path, "rb");
    TEST_ASSERT_NOT_NULL(f);
    static char buf[1 << 16];
    size_t n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    buf[n] = '\0';
    return cJSON_Parse(buf);
}

#define SP_BIRTH(extra)                                                                         \
    "{\"date\":\"1990-05-15\",\"time\":\"10:30\",\"place\":{\"latitude\":-23.5475,"            \
    "\"longitude\":-46.63611,\"tz_id\":\"America/Sao_Paulo\"},\"options\":{\"parts\":[\"eros\"]}" extra "}"

static void test_meta(void)
{
    Res r = call("GET", "/api/meta", NULL, NULL);
    TEST_ASSERT_EQUAL_INT(200, r.status);
    TEST_ASSERT_EQUAL_STRING("0.1.0", cJSON_GetObjectItem(r.json, "version")->valuestring);
    TEST_ASSERT_NOT_NULL(strstr(cJSON_GetObjectItem(r.json, "ephemeris")->valuestring, "Swiss Ephemeris 2."));
    TEST_ASSERT_TRUE(cJSON_IsNull(cJSON_GetObjectItem(r.json, "source_url")));
    TEST_ASSERT_EQUAL_INT(10, (int)strlen(cJSON_GetObjectItem(r.json, "geonames_import")->valuestring));
    cJSON_Delete(r.json);
}

static void test_compute_matches_fixture(void)
{
    Res r = call("POST", "/api/charts/compute", NULL, SP_BIRTH(""));
    TEST_ASSERT_EQUAL_INT(200, r.status);
    cJSON *fixture = load_json(ALGEDI_TEST_ROOT "/static/fixtures/compute-sao-paulo-1990.json");
    TEST_ASSERT_TRUE(cJSON_Compare(cJSON_GetObjectItem(fixture, "chart"), cJSON_GetObjectItem(r.json, "chart"), true));
    const cJSON *t = cJSON_GetObjectItem(r.json, "time");
    TEST_ASSERT_EQUAL_STRING("resolved", cJSON_GetObjectItem(t, "outcome")->valuestring);
    const cJSON *res = cJSON_GetObjectItem(t, "result");
    TEST_ASSERT_EQUAL_STRING("UTC−03:00", cJSON_GetObjectItem(res, "label")->valuestring);
    TEST_ASSERT_EQUAL_STRING("1990-05-15T13:30:00Z", cJSON_GetObjectItem(res, "utc")->valuestring);
    cJSON_Delete(fixture);
    cJSON_Delete(r.json);
}

#define GAP_BIRTH(fold)                                                                         \
    "{\"date\":\"2018-11-04\",\"time\":\"00:30:00\",\"place\":{\"latitude\":-23.5475,"         \
    "\"longitude\":-46.63611,\"tz_id\":\"America/Sao_Paulo\"},\"time_zone\":{\"mode\":\"auto\"," \
    "\"fold\":" fold "}}"

static void test_compute_gap(void)
{
    Res r = call("POST", "/api/charts/compute", NULL, GAP_BIRTH("null"));
    TEST_ASSERT_EQUAL_INT(409, r.status);
    TEST_ASSERT_EQUAL_STRING("time_gap", error_code(&r));
    const cJSON *t = cJSON_GetObjectItem(cJSON_GetObjectItem(r.json, "error"), "time");
    TEST_ASSERT_EQUAL_INT(2, cJSON_GetArraySize(cJSON_GetObjectItem(t, "options")));
    TEST_ASSERT_TRUE(cJSON_IsNull(cJSON_GetObjectItem(t, "result")));
    cJSON_Delete(r.json);

    r = call("POST", "/api/charts/compute", NULL, GAP_BIRTH("1"));
    TEST_ASSERT_EQUAL_INT(200, r.status);
    const cJSON *res = cJSON_GetObjectItem(cJSON_GetObjectItem(r.json, "time"), "result");
    TEST_ASSERT_EQUAL_INT(-7200, cJSON_GetObjectItem(res, "offset_sec")->valueint);
    TEST_ASSERT_EQUAL_STRING("UTC−02:00 · horário de verão", cJSON_GetObjectItem(res, "label")->valuestring);
    cJSON_Delete(r.json);
}

static void test_compute_errors(void)
{
    const struct { const char *body; int status; const char *code; const char *field; } cases[] = {
        {"{", 400, "invalid_json", ""},
        {"[]", 400, "invalid_field", "body"},
        {"{\"date\":\"1990-05-15\",\"time\":\"10:30\"}", 400, "invalid_field", "place"},
        {"{\"date\":\"1990-5-15\",\"time\":\"10:30\"}", 400, "invalid_field", "date"},
        {"{\"date\":\"1990-05-15\",\"time\":\"25:30\",\"place\":{\"latitude\":0,\"longitude\":0,\"tz_id\":\"Etc/UTC\"}}", 400, "invalid_field", "time"},
        {"{\"date\":\"1700-05-15\",\"time\":\"10:30\",\"place\":{\"latitude\":0,\"longitude\":0,\"tz_id\":\"Etc/UTC\"}}", 400, "invalid_field", "date"},
        {"{\"date\":\"1990-05-15\",\"time\":\"10:30\",\"place\":{\"latitude\":91,\"longitude\":0,\"tz_id\":\"Etc/UTC\"}}", 400, "invalid_field", "place.latitude"},
        {"{\"date\":\"1990-05-15\",\"time\":\"10:30\",\"place\":{\"latitude\":0,\"longitude\":0,\"tz_id\":\"../../etc/passwd\"}}", 400, "invalid_field", "place.tz_id"},
        {SP_BIRTH(",\"time_zone\":{\"fold\":2}"), 400, "invalid_field", "time_zone.fold"},
        {SP_BIRTH(",\"time_zone\":{\"mode\":\"manual\"}"), 400, "invalid_field", "time_zone.manual_offset_sec"},
        {SP_BIRTH(",\"time_zone\":{\"mode\":\"manual\",\"manual_offset_sec\":-10800.5}"), 400, "invalid_field", "time_zone.manual_offset_sec"},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        Res r = call("POST", "/api/charts/compute", NULL, cases[i].body);
        TEST_ASSERT_EQUAL_INT_MESSAGE(cases[i].status, r.status, cases[i].body);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(cases[i].code, error_code(&r), cases[i].body);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(cases[i].field, error_field(&r), cases[i].body);
        cJSON_Delete(r.json);
    }
    /* Opções inválidas. */
    const char *opts[] = {
        "{\"date\":\"1990-05-15\",\"time\":\"10:30\",\"place\":{\"latitude\":0,\"longitude\":0,\"tz_id\":\"Etc/UTC\"},\"options\":{\"parts\":[\"fortune\"]}}",
        "{\"date\":\"1990-05-15\",\"time\":\"10:30\",\"place\":{\"latitude\":0,\"longitude\":0,\"tz_id\":\"Etc/UTC\"},\"options\":{\"node_type\":\"x\"}}",
        "{\"date\":\"1990-05-15\",\"time\":\"10:30\",\"place\":{\"latitude\":0,\"longitude\":0,\"tz_id\":\"Etc/UTC\"},\"options\":{\"moieties\":{\"sun\":7}}}",
    };
    for (size_t i = 0; i < 3; i++) {
        Res r = call("POST", "/api/charts/compute", NULL, opts[i]);
        TEST_ASSERT_EQUAL_INT_MESSAGE(400, r.status, opts[i]);
        cJSON_Delete(r.json);
    }
    /* Rota desconhecida: 404 antes da checagem de mídia. */
    ApiRequest unknown = {.method = "POST", .path = "/api/nada"};
    ApiResponse o404;
    api_handle(api, &unknown, &o404);
    TEST_ASSERT_EQUAL_INT(404, o404.status);
    api_response_free(&o404);
    /* Content-Type errado. */
    ApiRequest req = {.method = "POST", .path = "/api/charts/compute", .content_type = "text/plain",
                      .body = "{}", .body_len = 2};
    ApiResponse out;
    api_handle(api, &req, &out);
    TEST_ASSERT_EQUAL_INT(415, out.status);
    api_response_free(&out);
    /* Verão forçado sem verão a menos de um ano. */
    Res r = call("POST", "/api/charts/compute", NULL,
                 "{\"date\":\"2021-06-01\",\"time\":\"12:00\",\"place\":{\"latitude\":-23.5,\"longitude\":-46.6,"
                 "\"tz_id\":\"America/Sao_Paulo\"},\"time_zone\":{\"mode\":\"dst\"}}");
    TEST_ASSERT_EQUAL_INT(422, r.status);
    TEST_ASSERT_EQUAL_STRING("time_mode_unavailable", error_code(&r));
    cJSON_Delete(r.json);
}

static void test_time_resolve(void)
{
    Res r = call("GET", "/api/time/resolve",
                 "date=2018-11-04&time=00%3A30&tz_id=America%2FSao_Paulo&longitude=-46.63", NULL);
    TEST_ASSERT_EQUAL_INT(200, r.status);
    TEST_ASSERT_EQUAL_STRING("gap", cJSON_GetObjectItem(r.json, "outcome")->valuestring);
    cJSON_Delete(r.json);

    r = call("GET", "/api/time/resolve", "date=1900-01-01&time=12:00&tz_id=America/Sao_Paulo&longitude=-47.06", NULL);
    TEST_ASSERT_EQUAL_INT(200, r.status);
    const cJSON *res = cJSON_GetObjectItem(r.json, "result");
    TEST_ASSERT_EQUAL_STRING("lmt", cJSON_GetObjectItem(res, "source")->valuestring);
    TEST_ASSERT_EQUAL_STRING("LMT UTC−03:08:14", cJSON_GetObjectItem(res, "label")->valuestring);
    cJSON_Delete(r.json);

    r = call("GET", "/api/time/resolve", "date=2019-06-01&time=12:00&tz_id=America/Sao_Paulo&longitude=-46.6&mode=dst", NULL);
    TEST_ASSERT_EQUAL_INT(200, r.status);
    TEST_ASSERT_EQUAL_STRING("borrowed_offset", cJSON_GetArrayItem(cJSON_GetObjectItem(r.json, "warnings"), 0)->valuestring);
    cJSON_Delete(r.json);

    const char *bad[] = {
        "time=12:00&tz_id=Etc/UTC&longitude=0",
        "date=2000-01-01&time=12:00&tz_id=Etc/UTC&longitude=nan",
        "date=2000-01-01&time=12:00&tz_id=Etc/UTC&longitude=0x10",
        "date=2000-01-01&time=12:00&tz_id=..%2F..%2Fetc%2Fpasswd&longitude=0",
        "date=2000-01-01&time=12:00&tz_id=Etc/UTC&tz_id=Etc/GMT&longitude=0",
        "date=2000-01-01&time=12:00&tz_id=Etc%00UTC&longitude=0",
        "date=2000-01-01&time=12:00&tz_id=Etc/UTC&longitude=0&fold=1.0",
        "date=2000-01-01&time=12:00&longitude=0&mode=manual",
        "date=2000-01-01&time=12:00&longitude=0&mode=manual&manual_offset_sec=0&tz_id=..%2Fx",
    };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        Res b = call("GET", "/api/time/resolve", bad[i], NULL);
        TEST_ASSERT_EQUAL_INT_MESSAGE(400, b.status, bad[i]);
        cJSON_Delete(b.json);
    }
}

static void test_geo_search(void)
{
    Res r = call("GET", "/api/geo/search", "q=sao%20paulo&limit=5", NULL);
    TEST_ASSERT_EQUAL_INT(200, r.status);
    const cJSON *first = cJSON_GetArrayItem(cJSON_GetObjectItem(r.json, "cities"), 0);
    TEST_ASSERT_EQUAL_STRING("São Paulo", cJSON_GetObjectItem(first, "name")->valuestring);
    TEST_ASSERT_EQUAL_STRING("America/Sao_Paulo", cJSON_GetObjectItem(first, "tz_id")->valuestring);
    cJSON_Delete(r.json);
    const char *bad[] = {"q=s", "", "q=sao&limit=0", "q=sao&limit=51", "q=sao&limit=5x"};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        Res b = call("GET", "/api/geo/search", bad[i], NULL);
        TEST_ASSERT_EQUAL_INT_MESSAGE(400, b.status, bad[i]);
        cJSON_Delete(b.json);
    }
}

#define REG(email, pw) "{\"email\":\"" email "\",\"password\":\"" pw "\",\"display_name\":\"Ana\"}"
#define LOGIN(email, pw) "{\"email\":\"" email "\",\"password\":\"" pw "\"}"

static void test_auth_flow(void)
{
    char cookie[128], csrf[64];
    Res r = call_auth("POST", "/api/auth/register", REG(" Ana@Example.com ", "senha-longa-1"), NULL, NULL);
    TEST_ASSERT_EQUAL_INT(201, r.status);
    TEST_ASSERT_EQUAL_STRING("ana@example.com", str_of(&r, "email"));
    TEST_ASSERT_NOT_NULL(strstr(last.headers, "HttpOnly; Secure; SameSite=Lax"));
    session_cookie(cookie, sizeof cookie);
    snprintf(csrf, sizeof csrf, "%s", str_of(&r, "csrf_token"));
    cJSON_Delete(r.json);

    r = call_auth("POST", "/api/auth/register", REG("ana@example.com", "outra-senha-2"), NULL, NULL);
    TEST_ASSERT_EQUAL_INT(409, r.status);
    TEST_ASSERT_EQUAL_STRING("email_taken", error_code(&r));
    cJSON_Delete(r.json);

    r = call_auth("GET", "/api/auth/me", NULL, cookie, NULL);
    TEST_ASSERT_EQUAL_INT(200, r.status);
    TEST_ASSERT_EQUAL_STRING(csrf, str_of(&r, "csrf_token"));
    cJSON_Delete(r.json);

    /* Logout sem o CSRF: 403; com: 204 e cookie apagado; depois, 401. */
    r = call_auth("POST", "/api/auth/logout", NULL, cookie, "errado");
    TEST_ASSERT_EQUAL_INT(403, r.status);
    cJSON_Delete(r.json);
    r = call_auth("POST", "/api/auth/logout", NULL, cookie, csrf);
    TEST_ASSERT_EQUAL_INT(204, r.status);
    TEST_ASSERT_NOT_NULL(strstr(last.headers, "Max-Age=0"));
    cJSON_Delete(r.json);
    r = call_auth("GET", "/api/auth/me", NULL, cookie, NULL);
    TEST_ASSERT_EQUAL_INT(401, r.status);
    cJSON_Delete(r.json);

    /* Login: senha errada 401; certa 200 com sessão nova. */
    r = call_auth("POST", "/api/auth/login", LOGIN("ana@example.com", "errada-errada"), NULL, NULL);
    TEST_ASSERT_EQUAL_INT(401, r.status);
    cJSON_Delete(r.json);
    r = call_auth("POST", "/api/auth/login", LOGIN("ANA@example.com", "senha-longa-1"), NULL, NULL);
    TEST_ASSERT_EQUAL_INT(200, r.status);
    char cookie2[128];
    session_cookie(cookie2, sizeof cookie2);
    TEST_ASSERT_NOT_EQUAL(0, strcmp(cookie, cookie2));
    cJSON_Delete(r.json);
    r = call_auth("GET", "/api/auth/me", NULL, cookie2, NULL);
    TEST_ASSERT_EQUAL_INT(200, r.status);
    cJSON_Delete(r.json);
}

static void test_auth_validation_and_origin(void)
{
    const struct { const char *body; const char *field; } bad[] = {
        {REG("sem-arroba", "senha-longa-1"), "email"},
        {REG("a@b@c", "senha-longa-1"), "email"},
        {REG("x@y.z", "curta"), "password"},
        {"{\"email\":\"x@y.z\",\"password\":\"senha-longa-1\",\"display_name\":\"\"}", "display_name"},
    };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        Res r = call_auth("POST", "/api/auth/register", bad[i].body, NULL, NULL);
        TEST_ASSERT_EQUAL_INT_MESSAGE(400, r.status, bad[i].body);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(bad[i].field, error_field(&r), bad[i].body);
        cJSON_Delete(r.json);
    }
    ApiRequest req = {.method = "POST", .path = "/api/auth/login", .content_type = "application/json",
                      .body = LOGIN("a@b.c", "x"), .body_len = strlen(LOGIN("a@b.c", "x")),
                      .host = "localhost:8080", .origin = "https://evil.example"};
    Res r = call_full(&req);
    TEST_ASSERT_EQUAL_INT(403, r.status);
    TEST_ASSERT_EQUAL_STRING("csrf_failed", error_code(&r));
    cJSON_Delete(r.json);
    req.origin = NULL;
    req.sec_fetch_site = "cross-site";
    r = call_full(&req);
    TEST_ASSERT_EQUAL_INT(403, r.status);
    cJSON_Delete(r.json);
    /* Cookie forjado ou malformado: 401. */
    r = call_auth("GET", "/api/auth/me", NULL, "algedi_session=AAAA; outro=1", NULL);
    TEST_ASSERT_EQUAL_INT(401, r.status);
    cJSON_Delete(r.json);
}

static void test_login_limiter(void)
{
    /* Conta inexistente e existente se comportam igual: 5 falhas livres,
       depois 429 com retry_after_sec. */
    const char *emails[] = {LOGIN("ninguem@example.com", "errada-errada"), LOGIN("ana@example.com", "errada-errada")};
    for (int e = 0; e < 2; e++) {
        for (int i = 0; i < 5; i++) {
            Res r = call_auth("POST", "/api/auth/login", emails[e], NULL, NULL);
            TEST_ASSERT_EQUAL_INT(401, r.status);
            cJSON_Delete(r.json);
        }
        Res r = call_auth("POST", "/api/auth/login", emails[e], NULL, NULL);
        TEST_ASSERT_EQUAL_INT_MESSAGE(429, r.status, emails[e]);
        const cJSON *ra = cJSON_GetObjectItem(cJSON_GetObjectItem(r.json, "error"), "retry_after_sec");
        TEST_ASSERT_TRUE(cJSON_IsNumber(ra) && ra->valueint >= 1);
        cJSON_Delete(r.json);
    }
}

static void test_register_limiter(void)
{
    /* 3 tentativas por e-mail (mesmo com erro de e-mail já usado); a 4ª: 429. */
    for (int i = 0; i < 3; i++) {
        Res r = call_auth("POST", "/api/auth/register", REG("limite@example.com", "senha-longa-1"), NULL, NULL);
        TEST_ASSERT_EQUAL_INT(i == 0 ? 201 : 409, r.status);
        cJSON_Delete(r.json);
    }
    Res r = call_auth("POST", "/api/auth/register", REG("limite@example.com", "senha-longa-1"), NULL, NULL);
    TEST_ASSERT_EQUAL_INT(429, r.status);
    TEST_ASSERT_EQUAL_STRING("too_many_attempts", error_code(&r));
    cJSON_Delete(r.json);
    /* Logout sem cookie: 204 sem Set-Cookie. */
    r = call_auth("POST", "/api/auth/logout", NULL, NULL, NULL);
    TEST_ASSERT_EQUAL_INT(204, r.status);
    TEST_ASSERT_EQUAL_STRING("", last.headers);
    cJSON_Delete(r.json);
}

/* Cadastra e devolve cookie e csrf. */
static void signup(const char *body, char *cookie, size_t clen, char *csrf, size_t slen)
{
    Res r = call_auth("POST", "/api/auth/register", body, NULL, NULL);
    TEST_ASSERT_EQUAL_INT(201, r.status);
    session_cookie(cookie, clen);
    snprintf(csrf, slen, "%s", str_of(&r, "csrf_token"));
    cJSON_Delete(r.json);
}

#define CHART_BODY(name, time, fold)                                                              \
    "{\"name\":\"" name "\",\"birth\":{\"date\":\"2018-11-04\",\"time\":\"" time "\","          \
    "\"place\":{\"city_id\":3448439,\"name\":\"São Paulo\",\"latitude\":-23.5475,"                 \
    "\"longitude\":-46.63611,\"tz_id\":\"America/Sao_Paulo\"},\"time_zone\":{\"mode\":\"auto\","   \
    "\"fold\":" fold "},\"options\":{\"parts\":[\"eros\"]}}}"

static void test_charts_and_notes(void)
{
    char ca[128], sa[64], cb[128], sb[64], path[96], id[32], body[256];
    signup(REG("dona@example.com", "senha-longa-1"), ca, sizeof ca, sa, sizeof sa);
    signup(REG("outra@example.com", "senha-longa-1"), cb, sizeof cb, sb, sizeof sb);

    /* Sem sessão 401; sem CSRF 403; lacuna sem fold 409. */
    Res r = call_auth("GET", "/api/charts", NULL, NULL, NULL);
    TEST_ASSERT_EQUAL_INT(401, r.status);
    cJSON_Delete(r.json);
    r = call_auth("POST", "/api/charts", CHART_BODY("Ana", "00:30", "1"), ca, NULL);
    TEST_ASSERT_EQUAL_INT(403, r.status);
    cJSON_Delete(r.json);
    r = call_auth("POST", "/api/charts", CHART_BODY("Ana", "00:30", "null"), ca, sa);
    TEST_ASSERT_EQUAL_INT(409, r.status);
    TEST_ASSERT_EQUAL_STRING("time_gap", error_code(&r));
    cJSON_Delete(r.json);
    r = call_auth("POST", "/api/charts", "{\"name\":\"\",\"birth\":{}}", ca, sa);
    TEST_ASSERT_EQUAL_INT(400, r.status);
    TEST_ASSERT_EQUAL_STRING("name", error_field(&r));
    cJSON_Delete(r.json);

    /* Cria, lê, lista, atualiza. */
    r = call_auth("POST", "/api/charts", CHART_BODY("Ana", "00:30", "1"), ca, sa);
    TEST_ASSERT_EQUAL_INT(201, r.status);
    snprintf(id, sizeof id, "%s", str_of(&r, "id"));
    const cJSON *saved = cJSON_GetObjectItem(r.json, "saved_time");
    TEST_ASSERT_EQUAL_INT(-7200, cJSON_GetObjectItem(saved, "utc_offset_sec")->valueint);
    TEST_ASSERT_TRUE(cJSON_IsTrue(cJSON_GetObjectItem(saved, "is_dst")));
    const cJSON *birth = cJSON_GetObjectItem(r.json, "birth");
    TEST_ASSERT_EQUAL_STRING("00:30:00", cJSON_GetObjectItem(birth, "time")->valuestring);
    TEST_ASSERT_EQUAL_INT(1, cJSON_GetObjectItem(cJSON_GetObjectItem(birth, "time_zone"), "fold")->valueint);
    TEST_ASSERT_NOT_NULL(cJSON_GetObjectItem(r.json, "chart"));
    TEST_ASSERT_EQUAL_INT(0, cJSON_GetArraySize(cJSON_GetObjectItem(r.json, "warnings")));
    cJSON_Delete(r.json);
    r = call_auth("POST", "/api/charts", CHART_BODY("Bruno", "12:00", "null"), ca, sa);
    TEST_ASSERT_EQUAL_INT(201, r.status);
    cJSON_Delete(r.json);

    snprintf(path, sizeof path, "/api/charts/%s", id);
    r = call_auth("GET", path, NULL, ca, NULL);
    TEST_ASSERT_EQUAL_INT(200, r.status);
    TEST_ASSERT_EQUAL_STRING("Ana", str_of(&r, "name"));
    cJSON_Delete(r.json);

    ApiRequest list = {.method = "GET", .path = "/api/charts", .query = "limit=1", .cookie = ca};
    r = call_full(&list);
    TEST_ASSERT_EQUAL_INT(200, r.status);
    TEST_ASSERT_EQUAL_INT(1, cJSON_GetArraySize(cJSON_GetObjectItem(r.json, "charts")));
    char q[96];
    snprintf(q, sizeof q, "limit=1&cursor=%s", str_of(&r, "next_cursor"));
    cJSON_Delete(r.json);
    list.query = q;
    r = call_full(&list);
    TEST_ASSERT_EQUAL_INT(200, r.status);
    TEST_ASSERT_EQUAL_INT(1, cJSON_GetArraySize(cJSON_GetObjectItem(r.json, "charts")));
    TEST_ASSERT_TRUE(cJSON_IsNull(cJSON_GetObjectItem(r.json, "next_cursor")));
    cJSON_Delete(r.json);
    list.query = "q=br";
    r = call_full(&list);
    TEST_ASSERT_EQUAL_INT(1, cJSON_GetArraySize(cJSON_GetObjectItem(r.json, "charts")));
    cJSON_Delete(r.json);
    list.query = "q=%25"; /* % é literal */
    r = call_full(&list);
    TEST_ASSERT_EQUAL_INT(0, cJSON_GetArraySize(cJSON_GetObjectItem(r.json, "charts")));
    cJSON_Delete(r.json);
    list.query = "cursor=lixo";
    r = call_full(&list);
    TEST_ASSERT_EQUAL_INT(400, r.status);
    cJSON_Delete(r.json);

    r = call_auth("PUT", path, CHART_BODY("Ana Maria", "00:30", "1"), ca, sa);
    TEST_ASSERT_EQUAL_INT(200, r.status);
    TEST_ASSERT_EQUAL_STRING("Ana Maria", str_of(&r, "name"));
    cJSON_Delete(r.json);

    /* Outro usuário: 404 em tudo. Id malformado: 404. */
    r = call_auth("GET", path, NULL, cb, NULL);
    TEST_ASSERT_EQUAL_INT(404, r.status);
    cJSON_Delete(r.json);
    r = call_auth("DELETE", path, NULL, cb, sb);
    TEST_ASSERT_EQUAL_INT(404, r.status);
    cJSON_Delete(r.json);
    r = call_auth("GET", "/api/charts/123", NULL, ca, NULL);
    TEST_ASSERT_EQUAL_INT(404, r.status);
    cJSON_Delete(r.json);

    /* Notas: do mapa, geral, alheia. */
    char npath[112];
    snprintf(npath, sizeof npath, "/api/charts/%s/notes", id);
    r = call_auth("POST", npath, "{\"title\":\"Retorno\",\"body_md\":\"Texto\\ncom **md**\"}", ca, sa);
    TEST_ASSERT_EQUAL_INT(201, r.status);
    TEST_ASSERT_EQUAL_STRING(id, str_of(&r, "chart_id"));
    char note[32];
    snprintf(note, sizeof note, "%s", str_of(&r, "id"));
    cJSON_Delete(r.json);
    r = call_auth("POST", npath, "{\"title\":\"x\",\"body_md\":\"y\"}", cb, sb);
    TEST_ASSERT_EQUAL_INT(404, r.status);
    cJSON_Delete(r.json);
    snprintf(body, sizeof body, "{\"title\":\"x\",\"body_md\":\"y\",\"chart_id\":\"%s\"}", id);
    r = call_auth("POST", "/api/notes", body, cb, sb);
    TEST_ASSERT_EQUAL_INT(404, r.status);
    cJSON_Delete(r.json);
    r = call_auth("POST", "/api/notes", "{\"title\":\"Geral\",\"body_md\":\"\",\"chart_id\":null}", ca, sa);
    TEST_ASSERT_EQUAL_INT(201, r.status);
    TEST_ASSERT_TRUE(cJSON_IsNull(cJSON_GetObjectItem(r.json, "chart_id")));
    cJSON_Delete(r.json);
    ApiRequest notes = {.method = "GET", .path = "/api/notes", .query = "general=true", .cookie = ca};
    r = call_full(&notes);
    TEST_ASSERT_EQUAL_INT(1, cJSON_GetArraySize(cJSON_GetObjectItem(r.json, "notes")));
    cJSON_Delete(r.json);
    notes.query = NULL;
    r = call_full(&notes);
    TEST_ASSERT_EQUAL_INT(2, cJSON_GetArraySize(cJSON_GetObjectItem(r.json, "notes")));
    cJSON_Delete(r.json);
    r = call_auth("GET", "/api/account/export", NULL, ca, NULL); /* contador liberado após o envio */
    TEST_ASSERT_EQUAL_INT(200, r.status);
    cJSON_Delete(r.json);
    r = call_auth("GET", npath, NULL, ca, NULL);
    TEST_ASSERT_EQUAL_INT(200, r.status);
    TEST_ASSERT_EQUAL_INT(1, cJSON_GetArraySize(cJSON_GetObjectItem(r.json, "notes")));
    TEST_ASSERT_EQUAL_STRING(id, cJSON_GetObjectItem(cJSON_GetArrayItem(cJSON_GetObjectItem(r.json, "notes"), 0),
                                                     "chart_id")->valuestring);
    cJSON_Delete(r.json);
    r = call_auth("GET", npath, NULL, cb, NULL);
    TEST_ASSERT_EQUAL_INT(404, r.status);
    cJSON_Delete(r.json);
    notes.query = "limit=1";
    r = call_full(&notes);
    TEST_ASSERT_EQUAL_INT(1, cJSON_GetArraySize(cJSON_GetObjectItem(r.json, "notes")));
    char nq[96];
    snprintf(nq, sizeof nq, "limit=1&cursor=%s", str_of(&r, "next_cursor"));
    cJSON_Delete(r.json);
    notes.query = nq;
    r = call_full(&notes);
    TEST_ASSERT_EQUAL_INT(1, cJSON_GetArraySize(cJSON_GetObjectItem(r.json, "notes")));
    TEST_ASSERT_TRUE(cJSON_IsNull(cJSON_GetObjectItem(r.json, "next_cursor")));
    cJSON_Delete(r.json);
    char one[64];
    snprintf(one, sizeof one, "/api/notes/%s", note);
    r = call_auth("PUT", one, "{\"title\":\"Novo\",\"body_md\":\"z\"}", ca, sa);
    TEST_ASSERT_EQUAL_INT(200, r.status);
    TEST_ASSERT_EQUAL_STRING("Novo", str_of(&r, "title"));
    cJSON_Delete(r.json);
    r = call_auth("GET", one, NULL, cb, NULL);
    TEST_ASSERT_EQUAL_INT(404, r.status);
    cJSON_Delete(r.json);

    /* Corpo com caractere de controle ou acima de 32 KiB: 400. */
    r = call_auth("PUT", one, "{\"title\":\"t\",\"body_md\":\"a\\u0001b\"}", ca, sa);
    TEST_ASSERT_EQUAL_INT(400, r.status);
    TEST_ASSERT_EQUAL_STRING("body_md", error_field(&r));
    cJSON_Delete(r.json);

    /* Offset salvo diferente do da tzdata atual: aviso tz_offset_changed. */
    sqlite3 *raw;
    TEST_ASSERT_EQUAL_INT(SQLITE_OK, sqlite3_open(DATA_DB, &raw));
    char sql[160];
    snprintf(sql, sizeof sql, "UPDATE charts SET utc_offset_sec = -10800, is_dst = 0 WHERE public_id = '%s'", id);
    TEST_ASSERT_EQUAL_INT(SQLITE_OK, sqlite3_exec(raw, sql, NULL, NULL, NULL));
    sqlite3_close(raw);
    r = call_auth("GET", path, NULL, ca, NULL);
    TEST_ASSERT_EQUAL_INT(200, r.status);
    const cJSON *w0 = cJSON_GetArrayItem(cJSON_GetObjectItem(r.json, "warnings"), 0);
    TEST_ASSERT_EQUAL_STRING("tz_offset_changed", cJSON_GetObjectItem(w0, "code")->valuestring);
    TEST_ASSERT_EQUAL_INT(-7200, cJSON_GetObjectItem(w0, "recalculated_offset_sec")->valueint);
    cJSON_Delete(r.json);

    /* Modo forçado salvo: sem borrowed_offset falso ao abrir. */
    r = call_auth("POST", "/api/charts",
                  "{\"name\":\"Std\",\"birth\":{\"date\":\"1990-05-15\",\"time\":\"10:30\",\"place\":{"
                  "\"latitude\":-23.5,\"longitude\":-46.6,\"tz_id\":\"America/Sao_Paulo\"},"
                  "\"time_zone\":{\"mode\":\"standard\"}}}", ca, sa);
    TEST_ASSERT_EQUAL_INT(201, r.status);
    char std_path[64];
    snprintf(std_path, sizeof std_path, "/api/charts/%s", str_of(&r, "id"));
    cJSON_Delete(r.json);
    r = call_auth("GET", std_path, NULL, ca, NULL);
    TEST_ASSERT_EQUAL_INT(0, cJSON_GetArraySize(cJSON_GetObjectItem(cJSON_GetObjectItem(r.json, "time"), "warnings")));
    cJSON_Delete(r.json);

    /* Fora da faixa do cálculo (UT antes de 1800-01-02): 400 e nada gravado. */
    r = call_auth("POST", "/api/charts",
                  "{\"name\":\"Velho\",\"birth\":{\"date\":\"1800-01-01\",\"time\":\"12:00\",\"place\":{"
                  "\"latitude\":-23.5,\"longitude\":-46.6,\"tz_id\":\"America/Sao_Paulo\"}}}", ca, sa);
    TEST_ASSERT_EQUAL_INT(400, r.status);
    TEST_ASSERT_EQUAL_STRING("birth.date", error_field(&r));
    cJSON_Delete(r.json);
    list.query = "q=Velho";
    r = call_full(&list);
    TEST_ASSERT_EQUAL_INT(0, cJSON_GetArraySize(cJSON_GetObjectItem(r.json, "charts")));
    cJSON_Delete(r.json);

    /* Excluir o mapa leva as notas dele. */
    r = call_auth("DELETE", path, NULL, ca, sa);
    TEST_ASSERT_EQUAL_INT(204, r.status);
    cJSON_Delete(r.json);
    r = call_auth("GET", one, NULL, ca, NULL);
    TEST_ASSERT_EQUAL_INT(404, r.status);
    cJSON_Delete(r.json);
}

static void test_account(void)
{
    char ca[128], sa[64], c2[128], s2[64];
    signup(REG("conta@example.com", "senha-longa-1"), ca, sizeof ca, sa, sizeof sa);
    Res r = call_auth("POST", "/api/charts", CHART_BODY("Ana", "12:00", "null"), ca, sa);
    TEST_ASSERT_EQUAL_INT(201, r.status);
    cJSON_Delete(r.json);

    /* Preferências: padrão, validação, gravação. */
    r = call_auth("GET", "/api/account/settings", NULL, ca, NULL);
    TEST_ASSERT_EQUAL_INT(200, r.status);
    TEST_ASSERT_EQUAL_STRING("night", str_of(&r, "theme"));
    TEST_ASSERT_TRUE(cJSON_IsNull(cJSON_GetObjectItem(r.json, "moieties")));
    cJSON_Delete(r.json);
    r = call_auth("PUT", "/api/account/settings", "{\"theme\":\"sepia\",\"node_type\":\"true\",\"default_parts\":[]}",
                  ca, sa);
    TEST_ASSERT_EQUAL_INT(400, r.status);
    TEST_ASSERT_EQUAL_STRING("theme", error_field(&r));
    cJSON_Delete(r.json);
    r = call_auth("PUT", "/api/account/settings",
                  "{\"theme\":\"parchment\",\"node_type\":\"mean\",\"default_parts\":[\"bogus\"]}", ca, sa);
    TEST_ASSERT_EQUAL_STRING("default_parts", error_field(&r));
    cJSON_Delete(r.json);
    r = call_auth("PUT", "/api/account/settings",
                  "{\"theme\":\"parchment\",\"node_type\":\"mean\",\"default_parts\":[\"eros\"],\"moieties\":{"
                  "\"sun\":15,\"moon\":12,\"mercury\":7,\"venus\":7,\"mars\":7.5,\"jupiter\":9,\"saturn\":9}}",
                  ca, NULL);
    TEST_ASSERT_EQUAL_INT(403, r.status);
    cJSON_Delete(r.json);
    r = call_auth("PUT", "/api/account/settings",
                  "{\"theme\":\"parchment\",\"node_type\":\"mean\",\"default_parts\":[\"eros\"],\"moieties\":{"
                  "\"sun\":15,\"moon\":12,\"mercury\":7,\"venus\":7,\"mars\":7.5,\"jupiter\":9,\"saturn\":9}}",
                  ca, sa);
    TEST_ASSERT_EQUAL_INT(200, r.status);
    cJSON_Delete(r.json);
    r = call_auth("PUT", "/api/account/settings",
                  "{\"theme\":\"night\",\"node_type\":\"true\",\"default_parts\":[\"nemesis\",\"eros\",\"eros\"],"
                  "\"moieties\":null}", ca, sa);
    TEST_ASSERT_EQUAL_INT(200, r.status);
    const cJSON *dp = cJSON_GetObjectItem(r.json, "default_parts");
    TEST_ASSERT_EQUAL_INT(2, cJSON_GetArraySize(dp));
    TEST_ASSERT_EQUAL_STRING("eros", cJSON_GetArrayItem(dp, 0)->valuestring);
    TEST_ASSERT_TRUE(cJSON_IsNull(cJSON_GetObjectItem(r.json, "moieties")));
    cJSON_Delete(r.json);
    r = call_auth("PUT", "/api/account/settings",
                  "{\"theme\":\"parchment\",\"node_type\":\"mean\",\"default_parts\":[\"eros\"],\"moieties\":{"
                  "\"sun\":15,\"moon\":12,\"mercury\":7,\"venus\":7,\"mars\":7.5,\"jupiter\":9,\"saturn\":9}}",
                  ca, sa);
    cJSON_Delete(r.json);
    r = call_auth("GET", "/api/account/settings", NULL, ca, NULL);
    TEST_ASSERT_EQUAL_STRING("parchment", str_of(&r, "theme"));
    TEST_ASSERT_EQUAL_DOUBLE(7.5, cJSON_GetObjectItem(cJSON_GetObjectItem(r.json, "moieties"), "mars")->valuedouble);
    cJSON_Delete(r.json);

    /* As camadas são persistidas na conta, validadas e preservadas por clientes antigos. */
    r = call_auth("PUT", "/api/account/settings",
                  "{\"theme\":\"night\",\"node_type\":\"true\",\"default_parts\":[],\"show_antiscia\":1}", ca, sa);
    TEST_ASSERT_EQUAL_INT(400, r.status);
    TEST_ASSERT_EQUAL_STRING("show_antiscia", error_field(&r));
    cJSON_Delete(r.json);
    r = call_auth("PUT", "/api/account/settings",
                  "{\"theme\":\"parchment\",\"node_type\":\"mean\",\"default_parts\":[\"eros\"],"
                  "\"show_antiscia\":true,\"show_contra_antiscia\":true}", ca, sa);
    TEST_ASSERT_EQUAL_INT(200, r.status);
    cJSON_Delete(r.json);
    r = call_auth("PUT", "/api/account/settings",
                  "{\"theme\":\"parchment\",\"node_type\":\"mean\",\"default_parts\":[\"eros\"]}", ca, sa);
    TEST_ASSERT_EQUAL_INT(200, r.status);
    TEST_ASSERT_TRUE(cJSON_IsTrue(cJSON_GetObjectItem(r.json, "show_antiscia")));
    TEST_ASSERT_TRUE(cJSON_IsTrue(cJSON_GetObjectItem(r.json, "show_contra_antiscia")));
    cJSON_Delete(r.json);
    r = call_auth("GET", "/api/account/settings", NULL, ca, NULL);
    TEST_ASSERT_TRUE(cJSON_IsTrue(cJSON_GetObjectItem(r.json, "show_antiscia")));
    TEST_ASSERT_TRUE(cJSON_IsTrue(cJSON_GetObjectItem(r.json, "show_contra_antiscia")));
    cJSON_Delete(r.json);
    char cb[128], sb[64];
    signup(REG("config-outra@example.com", "senha-longa-1"), cb, sizeof cb, sb, sizeof sb);
    r = call_auth("GET", "/api/account/settings", NULL, cb, NULL);
    TEST_ASSERT_TRUE(cJSON_IsFalse(cJSON_GetObjectItem(r.json, "show_antiscia")));
    TEST_ASSERT_TRUE(cJSON_IsFalse(cJSON_GetObjectItem(r.json, "show_contra_antiscia")));
    TEST_ASSERT_EQUAL_STRING("sect", str_of(&r, "chart_theme"));
    cJSON_Delete(r.json);

    r = call_auth("PUT", "/api/account/settings",
                  "{\"theme\":\"night\",\"node_type\":\"true\",\"default_parts\":[],\"chart_theme\":\"system\"}", cb, sb);
    TEST_ASSERT_EQUAL_INT(200, r.status);
    TEST_ASSERT_EQUAL_STRING("system", str_of(&r, "chart_theme"));
    cJSON_Delete(r.json);
    r = call_auth("PUT", "/api/account/settings",
                  "{\"theme\":\"night\",\"node_type\":\"true\",\"default_parts\":[]}", cb, sb);
    TEST_ASSERT_EQUAL_INT(200, r.status);
    TEST_ASSERT_EQUAL_STRING("system", str_of(&r, "chart_theme"));
    cJSON_Delete(r.json);
    r = call_auth("GET", "/api/account/settings", NULL, cb, NULL);
    TEST_ASSERT_EQUAL_STRING("system", str_of(&r, "chart_theme"));
    cJSON_Delete(r.json);
    r = call_auth("PUT", "/api/account/settings",
                  "{\"theme\":\"night\",\"node_type\":\"true\",\"default_parts\":[],\"chart_theme\":\"inválido\"}", cb, sb);
    TEST_ASSERT_EQUAL_INT(400, r.status);
    TEST_ASSERT_EQUAL_STRING("chart_theme", error_field(&r));
    cJSON_Delete(r.json);

    /* Paletas completas são persistidas e atualizações antigas as preservam. */
    r = call_auth("PUT", "/api/account/settings",
                  "{\"theme\":\"night\",\"node_type\":\"true\",\"default_parts\":[],\"visual_colors\":{"
                  "\"mode\":\"signs\",\"planets\":{\"sun\":\"#112233\",\"moon\":\"#112233\",\"mercury\":\"#112233\",\"venus\":\"#112233\",\"mars\":\"#112233\",\"jupiter\":\"#112233\",\"saturn\":\"#112233\"},"
                  "\"elements\":{\"fire\":\"#112233\",\"earth\":\"#112233\",\"air\":\"#112233\",\"water\":\"#112233\"},"
                  "\"signs\":{\"aries\":\"#abcdef\",\"taurus\":\"#112233\",\"gemini\":\"#112233\",\"cancer\":\"#112233\",\"leo\":\"#112233\",\"virgo\":\"#112233\",\"libra\":\"#112233\",\"scorpio\":\"#112233\",\"sagittarius\":\"#112233\",\"capricorn\":\"#112233\",\"aquarius\":\"#112233\",\"pisces\":\"#112233\"}}}", cb, sb);
    TEST_ASSERT_EQUAL_INT(200, r.status);
    cJSON_Delete(r.json);
    r = call_auth("PUT", "/api/account/settings",
                  "{\"theme\":\"night\",\"node_type\":\"true\",\"default_parts\":[]}", cb, sb);
    TEST_ASSERT_EQUAL_STRING("#abcdef", cJSON_GetObjectItem(cJSON_GetObjectItem(cJSON_GetObjectItem(r.json, "visual_colors"), "signs"), "aries")->valuestring);
    cJSON_Delete(r.json);
    r = call_auth("PUT", "/api/account/settings",
                  "{\"theme\":\"night\",\"node_type\":\"true\",\"default_parts\":[],\"visual_colors\":{\"mode\":\"signs\"}}", cb, sb);
    TEST_ASSERT_EQUAL_INT(400, r.status);
    TEST_ASSERT_EQUAL_STRING("visual_colors", error_field(&r));
    cJSON_Delete(r.json);
    r = call_auth("PUT", "/api/account/settings",
                  "{\"theme\":\"night\",\"node_type\":\"true\",\"default_parts\":[],\"visual_colors\":null}", cb, sb);
    TEST_ASSERT_EQUAL_INT(200, r.status);
    TEST_ASSERT_TRUE(cJSON_IsNull(cJSON_GetObjectItem(r.json, "visual_colors")));
    cJSON_Delete(r.json);

    /* Exportação: anexo com conta, preferências, mapas e notas; sem csrf. */
    r = call_auth("POST", "/api/notes", "{\"title\":\"Geral\",\"body_md\":\"linha \\\"1\\\"\\n2\"}", ca, sa);
    TEST_ASSERT_EQUAL_INT(201, r.status);
    cJSON_Delete(r.json);
    r = call_auth("POST", "/api/notes", "{\"title\":\"Outra\",\"body_md\":\"x\"}", ca, sa);
    TEST_ASSERT_EQUAL_INT(201, r.status);
    cJSON_Delete(r.json);
    r = call_auth("GET", "/api/account/export", NULL, ca, NULL);
    TEST_ASSERT_EQUAL_INT(200, r.status);
    TEST_ASSERT_NOT_NULL(strstr(last.headers, "attachment"));
    const cJSON *acc = cJSON_GetObjectItem(r.json, "account");
    TEST_ASSERT_EQUAL_STRING("conta@example.com", cJSON_GetObjectItem(acc, "email")->valuestring);
    TEST_ASSERT_NULL(cJSON_GetObjectItem(acc, "csrf_token"));
    TEST_ASSERT_EQUAL_INT(1, cJSON_GetArraySize(cJSON_GetObjectItem(r.json, "charts")));
    TEST_ASSERT_NOT_NULL(cJSON_GetObjectItem(cJSON_GetArrayItem(cJSON_GetObjectItem(r.json, "charts"), 0), "birth"));
    TEST_ASSERT_EQUAL_INT(2, cJSON_GetArraySize(cJSON_GetObjectItem(r.json, "notes")));
    TEST_ASSERT_EQUAL_STRING("parchment",
                             cJSON_GetObjectItem(cJSON_GetObjectItem(r.json, "settings"), "theme")->valuestring);
    TEST_ASSERT_TRUE(cJSON_IsTrue(cJSON_GetObjectItem(cJSON_GetObjectItem(r.json, "settings"), "show_antiscia")));
    TEST_ASSERT_TRUE(cJSON_IsTrue(cJSON_GetObjectItem(cJSON_GetObjectItem(r.json, "settings"), "show_contra_antiscia")));
    cJSON_Delete(r.json);

    /* Troca de senha: senha atual errada 400; certa 204, outras sessões caem. */
    Res l = call_auth("POST", "/api/auth/login", "{\"email\":\"conta@example.com\",\"password\":\"senha-longa-1\"}",
                      NULL, NULL);
    TEST_ASSERT_EQUAL_INT(200, l.status);
    session_cookie(c2, sizeof c2);
    snprintf(s2, sizeof s2, "%s", str_of(&l, "csrf_token"));
    cJSON_Delete(l.json);
    r = call_auth("PUT", "/api/account/password", "{\"current_password\":\"errada-123456\",\"new_password\":\"nova-senha-22\"}",
                  ca, sa);
    TEST_ASSERT_EQUAL_INT(400, r.status);
    TEST_ASSERT_EQUAL_STRING("current_password", error_field(&r));
    cJSON_Delete(r.json);
    r = call_auth("PUT", "/api/account/password", "{\"current_password\":\"senha-longa-1\",\"new_password\":\"curta\"}",
                  ca, sa);
    TEST_ASSERT_EQUAL_STRING("new_password", error_field(&r));
    cJSON_Delete(r.json);
    r = call_auth("PUT", "/api/account/password",
                  "{\"current_password\":\"senha-longa-1\",\"new_password\":\"nova-senha-22\"}", ca, sa);
    TEST_ASSERT_EQUAL_INT(204, r.status);
    TEST_ASSERT_NOT_NULL(strstr(last.headers, "Set-Cookie"));
    cJSON_Delete(r.json);
    session_cookie(ca, sizeof ca);
    r = call_auth("GET", "/api/auth/me", NULL, c2, NULL);
    TEST_ASSERT_EQUAL_INT(401, r.status);
    cJSON_Delete(r.json);
    r = call_auth("GET", "/api/auth/me", NULL, ca, NULL);
    TEST_ASSERT_EQUAL_INT(200, r.status);
    snprintf(sa, sizeof sa, "%s", str_of(&r, "csrf_token"));
    cJSON_Delete(r.json);

    /* Exclusão: senha errada 400; certa 204 e a conta some (login falha). */
    r = call_auth("DELETE", "/api/account", "{\"password\":\"senha-longa-1\"}", ca, sa);
    TEST_ASSERT_EQUAL_INT(400, r.status);
    cJSON_Delete(r.json);
    r = call_auth("DELETE", "/api/account", "{\"password\":\"nova-senha-22\"}", ca, sa);
    TEST_ASSERT_EQUAL_INT(204, r.status);
    cJSON_Delete(r.json);
    r = call_auth("GET", "/api/auth/me", NULL, ca, NULL);
    TEST_ASSERT_EQUAL_INT(401, r.status);
    cJSON_Delete(r.json);
    sqlite3 *raw;
    TEST_ASSERT_EQUAL_INT(SQLITE_OK, sqlite3_open(DATA_DB, &raw));
    sqlite3_stmt *st;
    TEST_ASSERT_EQUAL_INT(SQLITE_OK, sqlite3_prepare_v2(raw, "SELECT count(*) FROM users WHERE email = 'conta@example.com'",
                                                        -1, &st, NULL));
    TEST_ASSERT_EQUAL_INT(SQLITE_ROW, sqlite3_step(st));
    TEST_ASSERT_EQUAL_INT(0, sqlite3_column_int(st, 0));
    sqlite3_finalize(st);
    sqlite3_close(raw);
}

static void test_not_found(void)
{
    Res r = call("GET", "/api/charts/compute", NULL, NULL);
    TEST_ASSERT_EQUAL_INT(404, r.status);
    cJSON_Delete(r.json);
    r = call("GET", "/api/nada", NULL, NULL);
    TEST_ASSERT_EQUAL_INT(404, r.status);
    TEST_ASSERT_EQUAL_STRING("not_found", error_code(&r));
    cJSON_Delete(r.json);
}

int main(void)
{
    char err[512];
    FILE *cities = fopen(ALGEDI_TEST_ROOT "/tests/fixtures/geonames/cities.txt", "r");
    FILE *admin1 = fopen(ALGEDI_TEST_ROOT "/tests/fixtures/geonames/admin1.txt", "r");
    FILE *countries = fopen(ALGEDI_TEST_ROOT "/tests/fixtures/geonames/countries.txt", "r");
    GeonamesStats stats;
    if (!cities || !admin1 || !countries ||
        !geonames_import(cities, admin1, countries, GEO_DB, &stats, err, sizeof err)) {
        fprintf(stderr, "importação: %s\n", err);
        return 1;
    }
    fclose(cities);
    fclose(admin1);
    fclose(countries);
    if (sodium_init() < 0) {
        return 1;
    }
    unlink(DATA_DB);
    unlink(DATA_DB "-wal");
    unlink(DATA_DB "-shm");
    sqlite3 *data = db_open(DATA_DB, err, sizeof err);
    if (data == NULL || !db_migrate(data, err, sizeof err)) {
        fprintf(stderr, "data.db: %s\n", err);
        return 1;
    }
    db_close(data);
    if (astro_init(ALGEDI_TEST_ROOT "/ephe", err, sizeof err) != ASTRO_OK) {
        fprintf(stderr, "astro_init: %s\n", err);
        return 1;
    }
    ApiOptions o = {.zoneinfo_dir = ALGEDI_TEST_ROOT "/zoneinfo", .geo_db = GEO_DB, .source_url = "",
                    .max_pending_compute = 4, .geo_connections = 2, .data_db = DATA_DB,
                    .data_connections = 2, .session_days = 30, .argon2_opslimit = 1,
                    .argon2_memlimit_mb = 8, .login_max_failures = 5, .login_window_minutes = 15};
    api = api_create(&o, err, sizeof err);
    if (api == NULL) {
        fprintf(stderr, "api_create: %s\n", err);
        return 1;
    }
    UNITY_BEGIN();
    RUN_TEST(test_meta);
    RUN_TEST(test_compute_matches_fixture);
    RUN_TEST(test_compute_gap);
    RUN_TEST(test_compute_errors);
    RUN_TEST(test_time_resolve);
    RUN_TEST(test_geo_search);
    RUN_TEST(test_not_found);
    RUN_TEST(test_auth_flow);
    RUN_TEST(test_auth_validation_and_origin);
    RUN_TEST(test_login_limiter);
    RUN_TEST(test_register_limiter);
    RUN_TEST(test_charts_and_notes);
    RUN_TEST(test_account);
    int rc = UNITY_END();
    api_destroy(api);
    astro_shutdown();
    return rc;
}
