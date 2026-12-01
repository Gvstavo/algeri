/*
 * Testes do astro_core (fatia 2a): planetas, casas, nodos, seita e validação.
 *
 * Valores de referência de posição vêm dos exemplos resolvidos de Jean Meeus,
 * "Astronomical Algorithms" (2ª ed.): exemplo 25.b (Sol) e 47.a (Lua).
 * Os instantes dos exemplos estão em TD; aqui convertemos para UT com
 * ΔT = 59 s (valor de 1992).
 */
/* setenv/unsetenv (POSIX) para o teste de SE_EPHE_PATH. */
#define _POSIX_C_SOURCE 200809L

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <threads.h>
#include <unistd.h>

#include "astro_core.h"
#include "unity.h"

#define DELTA_T_1992_DAYS (59.0 / 86400.0)

/* São Paulo (Sé). */
#define SP_LAT (-23.5505)
#define SP_LON (-46.6333)

void setUp(void)
{
    char err[ASTRO_ERR_LEN] = "";
    TEST_ASSERT_EQUAL_MESSAGE(ASTRO_OK, astro_init(ALGEDI_TEST_EPHE_DIR, err, sizeof err), err);
}

void tearDown(void)
{
    astro_shutdown();
}

/* Diferença angular com sinal, em (-180, 180]. */
static double angle_diff(double a, double b)
{
    double d = astro_normalize(a - b);
    return d > 180.0 ? d - 360.0 : d;
}

static ChartResult compute_ok(double jd_ut, double lat, double lon, NodeType node)
{
    ChartInput in = {.jd_ut = jd_ut, .latitude = lat, .longitude = lon, .node_type = node};
    ChartResult r;
    char err[ASTRO_ERR_LEN] = "";
    AstroStatus st = astro_compute(&in, &r, err, sizeof err);
    TEST_ASSERT_EQUAL_MESSAGE(ASTRO_OK, st, err);
    return r;
}

/* --- Utilitários -------------------------------------------------------- */

static void test_normalize_and_sign(void)
{
    TEST_ASSERT_EQUAL_DOUBLE(10.0, astro_normalize(370.0));
    TEST_ASSERT_EQUAL_DOUBLE(350.0, astro_normalize(-10.0));
    TEST_ASSERT_EQUAL_DOUBLE(0.0, astro_normalize(360.0));
    TEST_ASSERT_EQUAL_INT(0, astro_sign_of(0.0));
    TEST_ASSERT_EQUAL_INT(0, astro_sign_of(29.999));
    TEST_ASSERT_EQUAL_INT(1, astro_sign_of(30.0));
    TEST_ASSERT_EQUAL_INT(11, astro_sign_of(-0.5));
    TEST_ASSERT_EQUAL_INT(-1, astro_sign_of(NAN));
    TEST_ASSERT_EQUAL_INT(-1, astro_sign_of(INFINITY));
}

static void test_julian_day(void)
{
    /* J2000.0: 2000-01-01 12:00 = JD 2451545.0 (Meeus, cap. 7). */
    TEST_ASSERT_DOUBLE_WITHIN(1e-9, 2451545.0, astro_julian_day(2000, 1, 1, 12.0));
    /* Meeus, exemplo 7.a: 1957-10-04 19:26:24 = JD 2436116.31. */
    TEST_ASSERT_DOUBLE_WITHIN(1e-6, 2436116.31, astro_julian_day(1957, 10, 4, 19.44));
}

/* --- Posições ------------------------------------------------------------ */

static void test_sun_meeus_25b(void)
{
    /* 1992-10-13 0h TD: longitude aparente 199°54'21,818" = 199,906061°. */
    ChartResult r = compute_ok(2448908.5 - DELTA_T_1992_DAYS, 0.0, 0.0, NODE_TRUE);
    TEST_ASSERT_DOUBLE_WITHIN(0.001, 0.0,
                              angle_diff(r.planets[PLANET_SUN].longitude, 199.906061));
    TEST_ASSERT_FALSE(r.planets[PLANET_SUN].retrograde);
}

static void test_moon_meeus_47a(void)
{
    /* 1992-04-12 0h TD: longitude aparente 133,167265° (λ 133,162655 + Δψ). */
    ChartResult r = compute_ok(2448724.5 - DELTA_T_1992_DAYS, 0.0, 0.0, NODE_TRUE);
    TEST_ASSERT_DOUBLE_WITHIN(0.005, 0.0,
                              angle_diff(r.planets[PLANET_MOON].longitude, 133.167265));
    /* Latitude eclíptica do exemplo: −3,229126°. */
    TEST_ASSERT_DOUBLE_WITHIN(0.005, -3.229126, r.planets[PLANET_MOON].latitude);
}

static void test_all_planets_in_range(void)
{
    ChartResult r = compute_ok(2451545.0, SP_LAT, SP_LON, NODE_TRUE);
    for (int p = 0; p < PLANET_COUNT; p++) {
        TEST_ASSERT_TRUE(r.planets[p].longitude >= 0.0 && r.planets[p].longitude < 360.0);
        TEST_ASSERT_EQUAL(r.planets[p].speed < 0.0, r.planets[p].retrograde);
    }
}

/* --- Casas --------------------------------------------------------------- */

static void test_placidus_invariants(void)
{
    ChartResult r = compute_ok(2451545.0, SP_LAT, SP_LON, NODE_TRUE);
    TEST_ASSERT_EQUAL(HOUSES_PLACIDUS, r.house_system);
    TEST_ASSERT_EQUAL_UINT(0u, r.warnings);
    TEST_ASSERT_DOUBLE_WITHIN(1e-9, 0.0, angle_diff(r.cusps[0], r.asc));
    TEST_ASSERT_DOUBLE_WITHIN(1e-9, 0.0, angle_diff(r.cusps[9], r.mc));
    for (int i = 0; i < 6; i++) {
        /* Cúspides opostas a 180°. */
        TEST_ASSERT_DOUBLE_WITHIN(1e-9, 0.0, angle_diff(r.cusps[i + 6], r.cusps[i] + 180.0));
    }
}

static void test_polar_latitude_uses_equal_houses(void)
{
    /* Tromsø (69,65° N): Placidus não existe; Casas Iguais a partir do ASC. */
    ChartResult r = compute_ok(2451545.0, 69.65, 18.96, NODE_TRUE);
    TEST_ASSERT_EQUAL(HOUSES_EQUAL, r.house_system);
    TEST_ASSERT_TRUE(r.warnings & CHART_WARN_PLACIDUS_FALLBACK);
    for (int i = 0; i < 12; i++) {
        TEST_ASSERT_DOUBLE_WITHIN(1e-9, 0.0, angle_diff(r.cusps[i], r.asc + 30.0 * i));
    }
}

/* --- Nodos --------------------------------------------------------------- */

static void test_nodes(void)
{
    ChartResult t = compute_ok(2451545.0, SP_LAT, SP_LON, NODE_TRUE);
    ChartResult m = compute_ok(2451545.0, SP_LAT, SP_LON, NODE_MEAN);

    TEST_ASSERT_DOUBLE_WITHIN(1e-9, 0.0,
                              angle_diff(t.south_node.longitude, t.north_node.longitude + 180.0));
    /* Nodo médio sempre retrógrado; verdadeiro e médio diferem menos de 2°. */
    TEST_ASSERT_TRUE(m.north_node.retrograde);
    TEST_ASSERT_TRUE(fabs(angle_diff(t.north_node.longitude, m.north_node.longitude)) < 2.0);
    TEST_ASSERT_TRUE(fabs(angle_diff(t.north_node.longitude, m.north_node.longitude)) > 0.0);
}

/* --- Seita --------------------------------------------------------------- */

static void test_sect(void)
{
    /* São Paulo, 2000-01-01: 15:00 UT = meio-dia local; 03:00 UT = meia-noite. */
    ChartResult day = compute_ok(astro_julian_day(2000, 1, 1, 15.0), SP_LAT, SP_LON, NODE_TRUE);
    ChartResult night = compute_ok(astro_julian_day(2000, 1, 1, 3.0), SP_LAT, SP_LON, NODE_TRUE);
    TEST_ASSERT_TRUE(day.diurnal);
    TEST_ASSERT_FALSE(night.diurnal);
}

/* --- Dignidades no mapa -------------------------------------------------- */

static void test_chart_fills_dignities(void)
{
    /* São Paulo, 1990-05-10 14:30 UT (diurno): Saturno 25° Capricórnio em
       domicílio e no próprio termo (+7); Sol 19° Touro peregrino (−5);
       ASC 27° Câncer com almuten Lua (6). */
    ChartResult r = compute_ok(astro_julian_day(1990, 5, 10, 14.5), SP_LAT, SP_LON, NODE_TRUE);
    TEST_ASSERT_TRUE(r.diurnal);
    TEST_ASSERT_EQUAL_INT(7, r.dignities[PLANET_SATURN].score);
    TEST_ASSERT_TRUE(r.dignities[PLANET_SUN].peregrine);
    TEST_ASSERT_EQUAL(PLANET_MOON, r.asc_rulers.domicile);
    TEST_ASSERT_EQUAL_INT(1, r.almuten_asc.count);
    TEST_ASSERT_EQUAL(PLANET_MOON, r.almuten_asc.planets[0]);
    TEST_ASSERT_EQUAL_INT(6, r.almuten_asc.score);
}

static void test_chart_fills_houses_and_joys(void)
{
    /* 1981-02-26 00:00 UT, 15,5° S 46,43° O (Placidus, noturno): Vênus na
       casa 5 e Saturno na 12 estão em júbilo; os demais não (decisão 0019). */
    ChartResult r = compute_ok(astro_julian_day(1981, 2, 26, 0.0), -15.5, -46.43, NODE_TRUE);
    TEST_ASSERT_EQUAL(HOUSES_PLACIDUS, r.house_system);
    const int houses[PLANET_COUNT] = {5, 2, 5, 5, 5, 12, 12};
    for (int p = 0; p < PLANET_COUNT; p++) {
        TEST_ASSERT_EQUAL_INT(houses[p], r.houses[p]);
        TEST_ASSERT_EQUAL(p == PLANET_VENUS || p == PLANET_SATURN, r.joys[p]);
    }
}

/* --- Validação e erros --------------------------------------------------- */

static void test_invalid_input(void)
{
    ChartResult r;
    char err[ASTRO_ERR_LEN];
    ChartInput bad_lat = {.jd_ut = 2451545.0, .latitude = 91.0, .longitude = 0.0};
    ChartInput bad_lon = {.jd_ut = 2451545.0, .latitude = 0.0, .longitude = 181.0};
    ChartInput too_early = {.jd_ut = ASTRO_JD_MIN - 1.0, .latitude = 0.0, .longitude = 0.0};
    ChartInput not_number = {.jd_ut = NAN, .latitude = 0.0, .longitude = 0.0};

    TEST_ASSERT_EQUAL(ASTRO_ERR_INVALID_INPUT, astro_compute(&bad_lat, &r, err, sizeof err));
    TEST_ASSERT_EQUAL(ASTRO_ERR_INVALID_INPUT, astro_compute(&bad_lon, &r, err, sizeof err));
    TEST_ASSERT_EQUAL(ASTRO_ERR_INVALID_INPUT, astro_compute(&too_early, &r, err, sizeof err));
    TEST_ASSERT_EQUAL(ASTRO_ERR_INVALID_INPUT, astro_compute(&not_number, &r, err, sizeof err));
    TEST_ASSERT_EQUAL(ASTRO_ERR_INVALID_INPUT, astro_compute(NULL, &r, err, sizeof err));
    ChartInput too_late = {.jd_ut = ASTRO_JD_MAX, .latitude = 0.0, .longitude = 0.0};
    ChartInput bad_node = {.jd_ut = 2451545.0, .node_type = (NodeType)99};
    TEST_ASSERT_EQUAL(ASTRO_ERR_INVALID_INPUT, astro_compute(&too_late, &r, err, sizeof err));
    TEST_ASSERT_EQUAL(ASTRO_ERR_INVALID_INPUT, astro_compute(&bad_node, &r, err, sizeof err));
    /* Buffer de erro ausente não pode quebrar. */
    TEST_ASSERT_EQUAL(ASTRO_ERR_INVALID_INPUT, astro_compute(&bad_lat, &r, NULL, 0));
}

static void test_period_boundaries(void)
{
    /* As bordas do período aceito precisam calcular de fato. */
    compute_ok(ASTRO_JD_MIN, SP_LAT, SP_LON, NODE_TRUE);
    compute_ok(ASTRO_JD_MIN, SP_LAT, SP_LON, NODE_MEAN);
    compute_ok(ASTRO_JD_MAX - 0.01, SP_LAT, SP_LON, NODE_TRUE);
    compute_ok(ASTRO_JD_MAX - 0.01, SP_LAT, SP_LON, NODE_MEAN);
}

static void test_not_initialized(void)
{
    astro_shutdown();
    ChartInput in = {.jd_ut = 2451545.0};
    ChartResult r;
    char err[ASTRO_ERR_LEN];
    TEST_ASSERT_EQUAL(ASTRO_ERR_NOT_INITIALIZED, astro_compute(&in, &r, err, sizeof err));
}

static void test_init_rejects_bad_paths(void)
{
    char err[ASTRO_ERR_LEN] = "";
    TEST_ASSERT_EQUAL(ASTRO_ERR_EPHEMERIS, astro_init("/pasta/que/nao/existe", err, sizeof err));
    TEST_ASSERT_TRUE(err[0] != '\0');
    TEST_ASSERT_EQUAL(ASTRO_ERR_EPHEMERIS, astro_init("ephe", err, sizeof err));
    TEST_ASSERT_EQUAL(ASTRO_ERR_EPHEMERIS, astro_init(NULL, err, sizeof err));
    TEST_ASSERT_EQUAL(ASTRO_ERR_EPHEMERIS,
                      astro_init(ALGEDI_TEST_EPHE_DIR ":.", err, sizeof err));

    /* Depois de uma inicialização que falhou, o cálculo é recusado. */
    ChartInput in = {.jd_ut = 2451545.0};
    ChartResult r;
    TEST_ASSERT_EQUAL(ASTRO_ERR_NOT_INITIALIZED, astro_compute(&in, &r, err, sizeof err));
}

static void test_init_requires_fixed_star_catalog(void)
{
    /* Pasta temporária com os .se1, mas sem o sefstars.txt. */
    char dir[] = "/tmp/algedi-ephe-XXXXXX";
    char link_pl[64], link_mo[64];
    TEST_ASSERT_NOT_NULL(mkdtemp(dir));
    snprintf(link_pl, sizeof link_pl, "%s/sepl_18.se1", dir);
    snprintf(link_mo, sizeof link_mo, "%s/semo_18.se1", dir);
    TEST_ASSERT_EQUAL_INT(0, symlink(ALGEDI_TEST_EPHE_DIR "/sepl_18.se1", link_pl));
    TEST_ASSERT_EQUAL_INT(0, symlink(ALGEDI_TEST_EPHE_DIR "/semo_18.se1", link_mo));

    char err[ASTRO_ERR_LEN] = "";
    AstroStatus st = astro_init(dir, err, sizeof err);
    unlink(link_pl);
    unlink(link_mo);
    rmdir(dir);
    TEST_ASSERT_EQUAL(ASTRO_ERR_EPHEMERIS, st);

    ChartInput in = {.jd_ut = 2451545.0};
    ChartResult r;
    TEST_ASSERT_EQUAL(ASTRO_ERR_NOT_INITIALIZED, astro_compute(&in, &r, err, sizeof err));
}

static void test_init_rejects_se_ephe_path_env(void)
{
    char err[ASTRO_ERR_LEN] = "";
    TEST_ASSERT_EQUAL_INT(0, setenv("SE_EPHE_PATH", "/tmp", 1));
    AstroStatus st = astro_init(ALGEDI_TEST_EPHE_DIR, err, sizeof err);
    unsetenv("SE_EPHE_PATH");
    TEST_ASSERT_EQUAL(ASTRO_ERR_EPHEMERIS, st);

    /* A recusa deixa o núcleo não inicializado, mesmo vindo de um init bom (setUp). */
    ChartInput in = {.jd_ut = 2451545.0};
    ChartResult r;
    TEST_ASSERT_EQUAL(ASTRO_ERR_NOT_INITIALIZED, astro_compute(&in, &r, err, sizeof err));
}

/* --- Concorrência -------------------------------------------------------- */

#define WORKERS 4

static int compute_in_thread(void *arg)
{
    ChartResult *out = arg;
    ChartInput in = {.jd_ut = 2451545.0, .latitude = SP_LAT, .longitude = SP_LON};
    char err[ASTRO_ERR_LEN] = "";
    return astro_compute(&in, out, err, sizeof err) == ASTRO_OK ? 0 : 1;
}

static void test_compute_from_other_threads(void)
{
    /* astro_init rodou nesta thread (setUp); o cálculo roda em outras. */
    ChartResult reference = compute_ok(2451545.0, SP_LAT, SP_LON, NODE_TRUE);
    thrd_t threads[WORKERS];
    ChartResult results[WORKERS];

    for (int i = 0; i < WORKERS; i++) {
        TEST_ASSERT_EQUAL(thrd_success, thrd_create(&threads[i], compute_in_thread, &results[i]));
    }
    for (int i = 0; i < WORKERS; i++) {
        int rc = -1;
        TEST_ASSERT_EQUAL(thrd_success, thrd_join(threads[i], &rc));
        TEST_ASSERT_EQUAL_INT(0, rc);
        TEST_ASSERT_EQUAL_DOUBLE(reference.planets[PLANET_MOON].longitude,
                                 results[i].planets[PLANET_MOON].longitude);
        TEST_ASSERT_EQUAL_DOUBLE(reference.asc, results[i].asc);
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_normalize_and_sign);
    RUN_TEST(test_julian_day);
    RUN_TEST(test_sun_meeus_25b);
    RUN_TEST(test_moon_meeus_47a);
    RUN_TEST(test_all_planets_in_range);
    RUN_TEST(test_placidus_invariants);
    RUN_TEST(test_polar_latitude_uses_equal_houses);
    RUN_TEST(test_nodes);
    RUN_TEST(test_sect);
    RUN_TEST(test_chart_fills_dignities);
    RUN_TEST(test_chart_fills_houses_and_joys);
    RUN_TEST(test_invalid_input);
    RUN_TEST(test_period_boundaries);
    RUN_TEST(test_not_initialized);
    RUN_TEST(test_init_rejects_bad_paths);
    RUN_TEST(test_init_requires_fixed_star_catalog);
    RUN_TEST(test_init_rejects_se_ephe_path_env);
    RUN_TEST(test_compute_from_other_threads);
    return UNITY_END();
}
