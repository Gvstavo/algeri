/* timegm (glibc) para calcular os instantes esperados. */
#define _DEFAULT_SOURCE

#include <math.h>
#include <string.h>
#include <time.h>

#include "tz_resolve.h"
#include "unity.h"

static TzContext ctx;

void setUp(void) {}
void tearDown(void) {}

/* Segundos Unix da data/hora tratada como UTC (a "hora local" crua). */
static int64_t local_seconds(int y, int mo, int d, int h, int mi)
{
    struct tm tm = {.tm_year = y - 1900, .tm_mon = mo - 1, .tm_mday = d, .tm_hour = h,
                    .tm_min = mi};
    return (int64_t)timegm(&tm);
}

static TzInput input(const char *tz, int y, int mo, int d, int h, int mi, double lon)
{
    return (TzInput){.year = y, .month = mo, .day = d, .hour = h, .minute = mi,
                     .tz_id = tz, .longitude = lon, .mode = TZ_MODE_AUTO, .fold = -1};
}

static TzResolution resolve_ok(const TzInput *in)
{
    TzResolution r;
    TEST_ASSERT_EQUAL_INT(TZ_OK, tz_resolve(&ctx, in, &r));
    return r;
}

static void assert_resolved(const TzInput *in, int offset, bool dst)
{
    TzResolution r = resolve_ok(in);
    TEST_ASSERT_EQUAL_INT(TZ_RESOLVED, r.outcome);
    TEST_ASSERT_TRUE(r.has_result);
    TEST_ASSERT_EQUAL_INT(offset, r.result.offset_sec);
    TEST_ASSERT_EQUAL(dst, r.result.is_dst);
    TEST_ASSERT_EQUAL_INT(TZ_SOURCE_TZDATA, r.result.source);
    TEST_ASSERT_EQUAL_INT64(
        local_seconds(in->year, in->month, in->day, in->hour, in->minute) - offset,
        r.result.utc_unix);
}

static void test_zone_list(void)
{
    TEST_ASSERT_TRUE(tz_id_is_valid("America/Sao_Paulo"));
    TEST_ASSERT_TRUE(tz_id_is_valid("America/Noronha"));
    TEST_ASSERT_TRUE(tz_id_is_valid("Brazil/East")); /* Link */
    TEST_ASSERT_TRUE(tz_id_is_valid("Etc/UTC"));
    TEST_ASSERT_FALSE(tz_id_is_valid("America/Atlantida"));
    TEST_ASSERT_FALSE(tz_id_is_valid("../../etc/passwd"));
    TEST_ASSERT_FALSE(tz_id_is_valid("/etc/localtime"));
    TEST_ASSERT_FALSE(tz_id_is_valid(""));
    TEST_ASSERT_FALSE(tz_id_is_valid(NULL));
    TEST_ASSERT_FALSE(tz_id_is_valid("zone.tab"));
    TEST_ASSERT_TRUE(strlen(tz_data_version()) >= 5);
}

static void test_common_and_after_2019(void)
{
    TzInput in = input("America/Sao_Paulo", 2020, 6, 1, 12, 0, -46.63);
    assert_resolved(&in, -10800, false);
    /* Verão 2018/2019 (até 17/02/2019) e nenhum verão depois do decreto. */
    in = input("America/Sao_Paulo", 2019, 1, 15, 12, 0, -46.63);
    assert_resolved(&in, -7200, true);
    in = input("America/Sao_Paulo", 2020, 1, 15, 12, 0, -46.63);
    assert_resolved(&in, -10800, false);
}

static void test_noronha_and_abroad(void)
{
    TzInput in = input("America/Noronha", 2020, 6, 1, 12, 0, -32.42);
    assert_resolved(&in, -7200, false);
    in = input("Europe/Lisbon", 1990, 7, 1, 12, 0, -9.14);
    assert_resolved(&in, 3600, true);
    in = input("Asia/Tokyo", 2000, 1, 1, 0, 0, 139.69);
    assert_resolved(&in, 32400, false);
}

static void test_two_states_same_year(void)
{
    /* Dezembro de 2010: São Paulo em verão, Bahia sem verão. */
    TzInput in = input("America/Sao_Paulo", 2010, 12, 1, 12, 0, -46.63);
    assert_resolved(&in, -7200, true);
    in = input("America/Bahia", 2010, 12, 1, 12, 0, -38.51);
    assert_resolved(&in, -10800, false);
}

static void test_gap(void)
{
    /* 04/11/2018: 00:00 → 01:00 em São Paulo; 00:30 não existe. */
    TzInput in = input("America/Sao_Paulo", 2018, 11, 4, 0, 30, -46.63);
    TzResolution r = resolve_ok(&in);
    TEST_ASSERT_EQUAL_INT(TZ_GAP, r.outcome);
    TEST_ASSERT_FALSE(r.has_result);
    TEST_ASSERT_EQUAL_INT(2, r.option_count);
    TEST_ASSERT_EQUAL_INT(-10800, r.options[0].offset_sec);
    TEST_ASSERT_FALSE(r.options[0].is_dst);
    TEST_ASSERT_EQUAL_INT(-7200, r.options[1].offset_sec);
    TEST_ASSERT_TRUE(r.options[1].is_dst);

    in.fold = 1;
    r = resolve_ok(&in);
    TEST_ASSERT_EQUAL_INT(TZ_GAP, r.outcome);
    TEST_ASSERT_TRUE(r.has_result);
    TEST_ASSERT_EQUAL_INT(-7200, r.result.offset_sec);
    TEST_ASSERT_EQUAL_INT64(local_seconds(2018, 11, 4, 0, 30) + 7200, r.result.utc_unix);
}

static void test_ambiguous(void)
{
    /* 17/02/2019: 00:00 → 23:00 do dia 16; 23:30 do dia 16 acontece duas vezes. */
    TzInput in = input("America/Sao_Paulo", 2019, 2, 16, 23, 30, -46.63);
    TzResolution r = resolve_ok(&in);
    TEST_ASSERT_EQUAL_INT(TZ_AMBIGUOUS, r.outcome);
    TEST_ASSERT_FALSE(r.has_result);
    TEST_ASSERT_EQUAL_INT(-7200, r.options[0].offset_sec); /* primeira vez: verão */
    TEST_ASSERT_TRUE(r.options[0].is_dst);
    TEST_ASSERT_EQUAL_INT(-10800, r.options[1].offset_sec);
    TEST_ASSERT_TRUE(r.options[0].utc_unix < r.options[1].utc_unix);

    in.fold = 0;
    r = resolve_ok(&in);
    TEST_ASSERT_TRUE(r.has_result);
    TEST_ASSERT_EQUAL_INT(-7200, r.result.offset_sec);
}

static void test_lmt_before_standard_time(void)
{
    /* São Paulo adotou a hora padrão em 1914: antes, LMT pela longitude da
       cidade de nascimento (Campinas, −47,06°), não a de São Paulo. */
    TzInput in = input("America/Sao_Paulo", 1900, 1, 1, 12, 0, -47.06);
    TzResolution r = resolve_ok(&in);
    TEST_ASSERT_EQUAL_INT(TZ_RESOLVED, r.outcome);
    TEST_ASSERT_EQUAL_INT(TZ_SOURCE_LMT, r.result.source);
    TEST_ASSERT_EQUAL_INT((int)lround(-47.06 * 240), r.result.offset_sec);
    TEST_ASSERT_EQUAL_STRING("LMT", r.result.abbr);

    in = input("America/Sao_Paulo", 1920, 1, 1, 12, 0, -47.06);
    assert_resolved(&in, -10800, false);

    /* Modo forçado antes de 1914: nada fora do trecho LMT a menos de um ano. */
    in = input("America/Sao_Paulo", 1900, 1, 1, 12, 0, -47.06);
    in.mode = TZ_MODE_STANDARD;
    TEST_ASSERT_EQUAL_INT(TZ_ERR_NOT_AVAILABLE, tz_resolve(&ctx, &in, &r));
}

static void test_lmt_boundary_far_longitude(void)
{
    /* São Paulo adota −03:00 em 01/01/1914 00:00 local (03:06:28 UTC). Cidade
       a −50°: LMT −03:20. Às 00:10 locais a LMT da longitude já cai depois da
       troca, mas −03:00 ainda cai antes: a lacuna nunca expõe a LMT da cidade
       de referência da zona. */
    TzInput in = input("America/Sao_Paulo", 1914, 1, 1, 0, 0, -50.0);
    TzResolution r;
    TEST_ASSERT_EQUAL_INT(TZ_OK, tz_resolve(&ctx, &in, &r));
    for (int i = 0; i < r.option_count; i++) {
        if (r.options[i].source == TZ_SOURCE_LMT || strcmp(r.options[i].abbr, "LMT") == 0) {
            TEST_ASSERT_EQUAL_INT(TZ_SOURCE_LMT, r.options[i].source);
            TEST_ASSERT_EQUAL_INT(-12000, r.options[i].offset_sec);
        }
    }
    if (r.has_result && r.result.source == TZ_SOURCE_LMT) {
        TEST_ASSERT_EQUAL_INT(-12000, r.result.offset_sec);
    }
}

static void test_forced_modes(void)
{
    TzInput in = input("America/Sao_Paulo", 2019, 6, 1, 12, 0, -46.63);
    in.mode = TZ_MODE_DST; /* nearest DST: verão que terminou em fev/2019 */
    TzResolution r = resolve_ok(&in);
    TEST_ASSERT_EQUAL_INT(-7200, r.result.offset_sec);
    TEST_ASSERT_TRUE(r.result.is_dst);

    in = input("America/Sao_Paulo", 2019, 1, 15, 12, 0, -46.63);
    in.mode = TZ_MODE_STANDARD;
    r = resolve_ok(&in);
    TEST_ASSERT_EQUAL_INT(-10800, r.result.offset_sec);
    TEST_ASSERT_FALSE(r.result.is_dst);

    /* Lacuna com modo forçado: escolhe a opção sem perguntar. */
    in = input("America/Sao_Paulo", 2018, 11, 4, 0, 30, -46.63);
    in.mode = TZ_MODE_STANDARD;
    r = resolve_ok(&in);
    TEST_ASSERT_TRUE(r.has_result);
    TEST_ASSERT_EQUAL_INT(-10800, r.result.offset_sec);

    /* Sem verão a menos de um ano. */
    in = input("America/Sao_Paulo", 2021, 6, 1, 12, 0, -46.63);
    in.mode = TZ_MODE_DST;
    TEST_ASSERT_EQUAL_INT(TZ_ERR_NOT_AVAILABLE, tz_resolve(&ctx, &in, &r));
    TEST_ASSERT_FALSE(r.has_result);

    in = input(NULL, 2000, 1, 1, 12, 0, 0);
    in.mode = TZ_MODE_MANUAL;
    in.manual_offset_sec = -9000;
    r = resolve_ok(&in);
    TEST_ASSERT_EQUAL_INT(TZ_SOURCE_MANUAL, r.result.source);
    TEST_ASSERT_EQUAL_INT64(local_seconds(2000, 1, 1, 12, 0) + 9000, r.result.utc_unix);

    in = input("America/Sao_Paulo", 2020, 6, 1, 12, 0, -45.0);
    in.mode = TZ_MODE_LMT;
    r = resolve_ok(&in);
    TEST_ASSERT_EQUAL_INT(TZ_SOURCE_LMT, r.result.source);
    TEST_ASSERT_EQUAL_INT(-10800, r.result.offset_sec);
}

static void test_invalid_input(void)
{
    TzResolution r;
    TzInput in = input("America/Sao_Paulo", 2019, 2, 29, 12, 0, -46.63);
    TEST_ASSERT_EQUAL_INT(TZ_ERR_INVALID_INPUT, tz_resolve(&ctx, &in, &r));
    in = input("America/Sao_Paulo", 1799, 12, 31, 12, 0, -46.63);
    TEST_ASSERT_EQUAL_INT(TZ_ERR_INVALID_INPUT, tz_resolve(&ctx, &in, &r));
    in = input("America/Sao_Paulo", 2000, 1, 1, 24, 0, -46.63);
    TEST_ASSERT_EQUAL_INT(TZ_ERR_INVALID_INPUT, tz_resolve(&ctx, &in, &r));
    in = input("America/Sao_Paulo", 2000, 1, 1, 12, 0, NAN);
    TEST_ASSERT_EQUAL_INT(TZ_ERR_INVALID_INPUT, tz_resolve(&ctx, &in, &r));
    in = input("America/Sao_Paulo", 2000, 1, 1, 12, 0, 0);
    in.fold = 2;
    TEST_ASSERT_EQUAL_INT(TZ_ERR_INVALID_INPUT, tz_resolve(&ctx, &in, &r));
    in.fold = -1;
    in.mode = (TzMode)99;
    TEST_ASSERT_EQUAL_INT(TZ_ERR_INVALID_INPUT, tz_resolve(&ctx, &in, &r));
    in.mode = TZ_MODE_MANUAL;
    in.manual_offset_sec = 19 * 3600;
    TEST_ASSERT_EQUAL_INT(TZ_ERR_INVALID_INPUT, tz_resolve(&ctx, &in, &r));
    in = input("../../../etc/passwd", 2000, 1, 1, 12, 0, 0);
    TEST_ASSERT_EQUAL_INT(TZ_ERR_UNKNOWN_ZONE, tz_resolve(&ctx, &in, &r));
    in = input(NULL, 2000, 1, 1, 12, 0, 0);
    TEST_ASSERT_EQUAL_INT(TZ_ERR_UNKNOWN_ZONE, tz_resolve(&ctx, &in, &r));
    TEST_ASSERT_EQUAL_INT(TZ_ERR_INVALID_INPUT, tz_resolve(NULL, &in, &r));
    TEST_ASSERT_EQUAL_INT(TZ_ERR_INVALID_INPUT, tz_resolve(&ctx, &in, NULL));
}

static void test_context(void)
{
    TzContext c;
    char err[256];
    TEST_ASSERT_EQUAL_INT(TZ_ERR_INVALID_INPUT, tz_context_init(&c, "zoneinfo", err, sizeof err));
    TEST_ASSERT_EQUAL_INT(TZ_ERR_ZONEINFO, tz_context_init(&c, "/nonexistent", err, sizeof err));
    TEST_ASSERT_EQUAL_INT(TZ_OK, tz_context_init(&c, ALGEDI_TEST_ZONEINFO "/", err, sizeof err));
    TEST_ASSERT_EQUAL_STRING(ALGEDI_TEST_ZONEINFO, c.zoneinfo_dir);

    /* Contexto sem zoneinfo configurada: não cai no TZDIR compilado. */
    TzContext empty = {.zoneinfo_dir = ""};
    TzInput in = input("America/Sao_Paulo", 2020, 6, 1, 12, 0, -46.63);
    TzResolution r;
    TEST_ASSERT_EQUAL_INT(TZ_ERR_ZONEINFO, tz_resolve(&empty, &in, &r));
}

static void test_julian_day(void)
{
    TEST_ASSERT_EQUAL_DOUBLE(2440587.5, tz_unix_to_jd(0));
    /* J2000.0: 2000-01-01 12:00 UTC. */
    TEST_ASSERT_DOUBLE_WITHIN(1e-9, 2451545.0, tz_unix_to_jd(local_seconds(2000, 1, 1, 12, 0)));
}

int main(void)
{
    char err[256];
    if (tz_context_init(&ctx, ALGEDI_TEST_ZONEINFO, err, sizeof err) != TZ_OK) {
        return 1;
    }
    UNITY_BEGIN();
    RUN_TEST(test_zone_list);
    RUN_TEST(test_common_and_after_2019);
    RUN_TEST(test_noronha_and_abroad);
    RUN_TEST(test_two_states_same_year);
    RUN_TEST(test_gap);
    RUN_TEST(test_ambiguous);
    RUN_TEST(test_lmt_before_standard_time);
    RUN_TEST(test_lmt_boundary_far_longitude);
    RUN_TEST(test_forced_modes);
    RUN_TEST(test_invalid_input);
    RUN_TEST(test_context);
    RUN_TEST(test_julian_day);
    return UNITY_END();
}
