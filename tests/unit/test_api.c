/* Testes das rotas JSON (src/api), chamadas diretamente, sem HTTP. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "api.h"
#include "astro_core.h"
#include "cJSON.h"
#include "geonames_import.h"
#include "unity.h"

#define GEO_DB ALGEDI_TEST_TMP "/api_test_geo.db"

static Api *api;

void setUp(void) {}
void tearDown(void) {}

typedef struct {
    int status;
    cJSON *json;
} Res;

static Res call(const char *method, const char *path, const char *query, const char *body)
{
    ApiRequest req = {.method = method, .path = path, .query = query,
                      .content_type = body ? "application/json" : NULL,
                      .body = body, .body_len = body ? strlen(body) : 0};
    ApiResponse out;
    api_handle(api, &req, &out);
    Res r = {.status = out.status, .json = cJSON_Parse(out.body)};
    TEST_ASSERT_NOT_NULL_MESSAGE(r.json, out.body);
    api_response_free(&out);
    return r;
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
    if (astro_init(ALGEDI_TEST_ROOT "/ephe", err, sizeof err) != ASTRO_OK) {
        fprintf(stderr, "astro_init: %s\n", err);
        return 1;
    }
    ApiOptions o = {.zoneinfo_dir = ALGEDI_TEST_ROOT "/zoneinfo", .geo_db = GEO_DB, .source_url = "",
                    .max_pending_compute = 4, .geo_connections = 2};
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
    int rc = UNITY_END();
    api_destroy(api);
    astro_shutdown();
    return rc;
}
