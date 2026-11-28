/*
 * Testes de aspectos, partes e estrelas fixas (fatia 2c).
 * Convenções: docs/decisions/0004.
 */
#include <math.h>
#include <string.h>

#include "aspects.h"
#include "parts.h"
#include "stars.h"
#include "tables/fixed_stars.h"
#include "unity.h"

static const double default_moieties[PLANET_COUNT] = ASTRO_DEFAULT_MOIETIES;

void setUp(void)
{
    char err[ASTRO_ERR_LEN] = "";
    TEST_ASSERT_EQUAL_MESSAGE(ASTRO_OK, astro_init(ALGEDI_TEST_EPHE_DIR, err, sizeof err), err);
}

void tearDown(void)
{
    astro_shutdown();
}

/* Planetas afastados uns dos outros (nenhum aspecto entre eles), exceto os
   que o teste reposiciona. Separações de 51,4° não caem em nenhuma orbe. */
static void spread(BodyPosition planets[PLANET_COUNT])
{
    for (int p = 0; p < PLANET_COUNT; p++) {
        planets[p] = (BodyPosition){.longitude = p * (360.0 / 7.0) + 25.0, .speed = 0.0};
    }
}

static const Aspect *find_aspect(const Aspect *list, int n, Planet a, Planet b)
{
    for (int i = 0; i < n; i++) {
        if (list[i].first == a && list[i].second == b) {
            return &list[i];
        }
    }
    return NULL;
}

/* --- Aspectos ------------------------------------------------------------ */

static void test_aspect_orb_is_sum_of_moieties(void)
{
    BodyPosition pl[PLANET_COUNT];
    Aspect out[ASTRO_MAX_ASPECTS];

    /* Sol (7,5) + Lua (6) = 13,5: quadratura a 13,4° de orbe entra; a 13,6°, não. */
    spread(pl);
    pl[PLANET_SUN].longitude = 10.0;
    pl[PLANET_MOON].longitude = 10.0 + 90.0 + 13.4;
    int n = aspects_compute(pl, default_moieties, out);
    const Aspect *a = find_aspect(out, n, PLANET_SUN, PLANET_MOON);
    TEST_ASSERT_NOT_NULL(a);
    TEST_ASSERT_EQUAL(ASPECT_SQUARE, a->type);
    TEST_ASSERT_DOUBLE_WITHIN(1e-9, 13.4, a->orb);

    pl[PLANET_MOON].longitude = 10.0 + 90.0 + 13.6;
    n = aspects_compute(pl, default_moieties, out);
    TEST_ASSERT_NULL(find_aspect(out, n, PLANET_SUN, PLANET_MOON));

    /* Mercúrio (3,5) + Vênus (3,5) = 7: sextil a 7,1° não entra. */
    spread(pl);
    pl[PLANET_MERCURY].longitude = 200.0;
    pl[PLANET_VENUS].longitude = 200.0 + 60.0 + 7.1;
    n = aspects_compute(pl, default_moieties, out);
    TEST_ASSERT_NULL(find_aspect(out, n, PLANET_MERCURY, PLANET_VENUS));
}

static void test_aspect_across_aries_point(void)
{
    BodyPosition pl[PLANET_COUNT];
    Aspect out[ASTRO_MAX_ASPECTS];
    spread(pl);
    pl[PLANET_MARS].longitude = 358.0;
    pl[PLANET_JUPITER].longitude = 3.0; /* conjunção a 5° (orbe permitida 8,25) */
    int n = aspects_compute(pl, default_moieties, out);
    const Aspect *a = find_aspect(out, n, PLANET_MARS, PLANET_JUPITER);
    TEST_ASSERT_NOT_NULL(a);
    TEST_ASSERT_EQUAL(ASPECT_CONJUNCTION, a->type);
    TEST_ASSERT_DOUBLE_WITHIN(1e-9, 5.0, a->orb);
}

static void test_applying_and_separating(void)
{
    BodyPosition pl[PLANET_COUNT];
    Aspect out[ASTRO_MAX_ASPECTS];

    /* Lua rápida atrás do Sol, chegando à conjunção: aplicativa. */
    spread(pl);
    pl[PLANET_SUN] = (BodyPosition){.longitude = 100.0, .speed = 1.0};
    pl[PLANET_MOON] = (BodyPosition){.longitude = 95.0, .speed = 13.0};
    int n = aspects_compute(pl, default_moieties, out);
    const Aspect *a = find_aspect(out, n, PLANET_SUN, PLANET_MOON);
    TEST_ASSERT_NOT_NULL(a);
    TEST_ASSERT_TRUE(a->applying);

    /* Lua já à frente do Sol: separativa. */
    pl[PLANET_MOON].longitude = 105.0;
    n = aspects_compute(pl, default_moieties, out);
    a = find_aspect(out, n, PLANET_SUN, PLANET_MOON);
    TEST_ASSERT_NOT_NULL(a);
    TEST_ASSERT_FALSE(a->applying);

    /* Oposição com Saturno retrógrado. Sol em 10°, Saturno em 194°: o menor
       arco é 176° e cresce (o Sol avança e Saturno recua): aplicativa. */
    spread(pl);
    pl[PLANET_SUN] = (BodyPosition){.longitude = 10.0, .speed = 1.0};
    pl[PLANET_SATURN] = (BodyPosition){.longitude = 194.0, .speed = -0.05};
    n = aspects_compute(pl, default_moieties, out);
    a = find_aspect(out, n, PLANET_SUN, PLANET_SATURN);
    TEST_ASSERT_NOT_NULL(a);
    TEST_ASSERT_EQUAL(ASPECT_OPPOSITION, a->type);
    TEST_ASSERT_TRUE(a->applying);

    /* Saturno em 186°: o menor arco (176°) diminui, afastando-se de 180°. */
    pl[PLANET_SATURN].longitude = 186.0;
    n = aspects_compute(pl, default_moieties, out);
    a = find_aspect(out, n, PLANET_SUN, PLANET_SATURN);
    TEST_ASSERT_NOT_NULL(a);
    TEST_ASSERT_EQUAL(ASPECT_OPPOSITION, a->type);
    TEST_ASSERT_FALSE(a->applying);
}

static void test_custom_moieties(void)
{
    BodyPosition pl[PLANET_COUNT];
    Aspect out[ASTRO_MAX_ASPECTS];
    double tight[PLANET_COUNT] = {1, 1, 1, 1, 1, 1, 1};
    spread(pl);
    pl[PLANET_SUN].longitude = 10.0;
    pl[PLANET_MOON].longitude = 10.0 + 120.0 + 3.0;
    int n = aspects_compute(pl, default_moieties, out);
    TEST_ASSERT_NOT_NULL(find_aspect(out, n, PLANET_SUN, PLANET_MOON));
    n = aspects_compute(pl, tight, out);
    TEST_ASSERT_NULL(find_aspect(out, n, PLANET_SUN, PLANET_MOON));
}

/* --- Partes -------------------------------------------------------------- */

static void test_parts_day_and_night(void)
{
    BodyPosition pl[PLANET_COUNT];
    double out[PART_COUNT];
    spread(pl);
    pl[PLANET_SUN].longitude = 40.0;
    pl[PLANET_MOON].longitude = 100.0;
    pl[PLANET_MERCURY].longitude = 50.0;
    pl[PLANET_VENUS].longitude = 70.0;
    pl[PLANET_MARS].longitude = 200.0;
    pl[PLANET_JUPITER].longitude = 250.0;
    pl[PLANET_SATURN].longitude = 300.0;
    double asc = 10.0;

    unsigned present = parts_compute(asc, pl, true, PARTS_OPTIONAL, out);
    TEST_ASSERT_EQUAL_UINT(PARTS_DEFAULT | PARTS_OPTIONAL, present);
    /* De dia: Fortuna = ASC + Lua − Sol = 70; Espírito = ASC + Sol − Lua = 310. */
    TEST_ASSERT_DOUBLE_WITHIN(1e-9, 70.0, out[PART_FORTUNE]);
    TEST_ASSERT_DOUBLE_WITHIN(1e-9, 310.0, out[PART_SPIRIT]);
    TEST_ASSERT_DOUBLE_WITHIN(1e-9, astro_normalize(10 + 70 - 310), out[PART_EROS]);
    TEST_ASSERT_DOUBLE_WITHIN(1e-9, astro_normalize(10 + 70 - 50), out[PART_NECESSITY]);
    TEST_ASSERT_DOUBLE_WITHIN(1e-9, astro_normalize(10 + 70 - 200), out[PART_COURAGE]);
    TEST_ASSERT_DOUBLE_WITHIN(1e-9, astro_normalize(10 + 250 - 310), out[PART_VICTORY]);
    TEST_ASSERT_DOUBLE_WITHIN(1e-9, astro_normalize(10 + 70 - 300), out[PART_NEMESIS]);

    /* À noite as fórmulas se invertem: Fortuna e Espírito trocam de lugar. */
    present = parts_compute(asc, pl, false, 0, out);
    TEST_ASSERT_EQUAL_UINT(PARTS_DEFAULT, present);
    TEST_ASSERT_DOUBLE_WITHIN(1e-9, 310.0, out[PART_FORTUNE]);
    TEST_ASSERT_DOUBLE_WITHIN(1e-9, 70.0, out[PART_SPIRIT]);

    /* Nêmesis noturna = ASC + Saturno − Fortuna(noturna). */
    parts_compute(asc, pl, false, PART_BIT(PART_NEMESIS), out);
    TEST_ASSERT_DOUBLE_WITHIN(1e-9, astro_normalize(10 + 300 - 310), out[PART_NEMESIS]);
}

/* --- Estrelas fixas ------------------------------------------------------ */

static void test_star_list(void)
{
    int behenian = 0, royal = 0;
    for (int s = 0; s < ASTRO_STAR_COUNT; s++) {
        TEST_ASSERT_NOT_NULL(astro_star_name(s));
        behenian += astro_star_is_behenian(s);
        royal += astro_star_is_royal(s);
    }
    TEST_ASSERT_EQUAL_INT(15, behenian);
    TEST_ASSERT_EQUAL_INT(4, royal);
    TEST_ASSERT_NULL(astro_star_name(-1));
    TEST_ASSERT_NULL(astro_star_name(ASTRO_STAR_COUNT));
}

static void test_star_orbs(void)
{
    TEST_ASSERT_EQUAL_DOUBLE(1.5, stars_orb_for(1.5));
    TEST_ASSERT_EQUAL_DOUBLE(1.5, stars_orb_for(-1.46)); /* Sirius */
    TEST_ASSERT_EQUAL_DOUBLE(1.0, stars_orb_for(1.51));
}

static void test_conjunctions(void)
{
    ChartResult r;
    memset(&r, 0, sizeof r);
    /* Todos os pontos longe das estrelas, exceto os reposicionados. */
    for (int p = 0; p < PLANET_COUNT; p++) {
        r.planets[p].longitude = 300.0;
    }
    r.asc = r.mc = r.north_node.longitude = r.south_node.longitude = r.parts[PART_FORTUNE] = 300.0;
    for (int s = 0; s < ASTRO_STAR_COUNT; s++) {
        r.stars[s] = (StarPosition){.longitude = 10.0, .magnitude = 2.0};
    }
    r.stars[0].magnitude = 1.0; /* 1ª magnitude: orbe 1°30' */

    r.planets[PLANET_MARS].longitude = 11.2; /* 1,2° das estrelas */
    stars_find_conjunctions(&r);
    TEST_ASSERT_EQUAL_INT(1, r.star_conjunction_count); /* só a de 1ª magnitude */
    TEST_ASSERT_EQUAL_INT(0, r.star_conjunctions[0].star);
    TEST_ASSERT_EQUAL_INT(PLANET_MARS, r.star_conjunctions[0].point);
    TEST_ASSERT_DOUBLE_WITHIN(1e-9, 1.2, r.star_conjunctions[0].orb);

    /* DSC (ASC + 180) em 10°: conjunção com o ângulo oposto ao ASC. */
    r.planets[PLANET_MARS].longitude = 300.0;
    r.asc = 190.0;
    stars_find_conjunctions(&r);
    TEST_ASSERT_EQUAL_INT(ASTRO_STAR_COUNT, r.star_conjunction_count);
    TEST_ASSERT_EQUAL_INT(CHART_POINT_DSC, r.star_conjunctions[0].point);

    /* Pior caso: pontos sobre todas as estrelas. ASC e MC em 10° deixam DSC e
       IC em 190°, então são 12 pontos × 35 estrelas, todos registrados. */
    for (int p = 0; p < PLANET_COUNT; p++) {
        r.planets[p].longitude = 10.0;
    }
    r.asc = r.mc = r.north_node.longitude = r.south_node.longitude = r.parts[PART_FORTUNE] = 10.0;
    stars_find_conjunctions(&r);
    TEST_ASSERT_EQUAL_INT(12 * ASTRO_STAR_COUNT, r.star_conjunction_count);
    TEST_ASSERT_TRUE(r.star_conjunction_count <= ASTRO_MAX_STAR_CONJUNCTIONS);
}

/* --- Integração com astro_compute --------------------------------------- */

static void test_chart_includes_aspects_parts_stars(void)
{
    ChartInput in = {
        .jd_ut = astro_julian_day(1990, 5, 10, 14.5),
        .latitude = -23.5505,
        .longitude = -46.6333,
        .optional_parts = PARTS_OPTIONAL,
    };
    ChartResult r;
    char err[ASTRO_ERR_LEN] = "";
    TEST_ASSERT_EQUAL_MESSAGE(ASTRO_OK, astro_compute(&in, &r, err, sizeof err), err);

    TEST_ASSERT_TRUE(r.aspect_count > 0);
    TEST_ASSERT_EQUAL_UINT(PARTS_DEFAULT | PARTS_OPTIONAL, r.parts_present);
    /* Fortuna diurna = ASC + Lua − Sol. */
    TEST_ASSERT_DOUBLE_WITHIN(
        1e-9, astro_normalize(r.asc + r.planets[PLANET_MOON].longitude -
                              r.planets[PLANET_SUN].longitude),
        r.parts[PART_FORTUNE]);
    TEST_ASSERT_TRUE(r.almuten_fortune.count >= 1);

    /* Todas as estrelas resolvidas, com magnitude plausível. Regulus (J2000:
       λ ≈ 149,8°) avança ~50″ por ano por precessão. */
    for (int s = 0; s < ASTRO_STAR_COUNT; s++) {
        TEST_ASSERT_TRUE(r.stars[s].magnitude > -2.0 && r.stars[s].magnitude < 3.0);
    }
    int regulus = -1;
    for (int s = 0; s < ASTRO_STAR_COUNT; s++) {
        if (strcmp(astro_star_name(s), "Regulus") == 0) {
            regulus = s;
        }
    }
    TEST_ASSERT_TRUE(regulus >= 0);
    TEST_ASSERT_DOUBLE_WITHIN(0.01, 1.40, r.stars[regulus].magnitude);
    ChartInput j2000 = {.jd_ut = 2451545.0};
    TEST_ASSERT_EQUAL(ASTRO_OK, astro_compute(&j2000, &r, err, sizeof err));
    TEST_ASSERT_DOUBLE_WITHIN(0.05, 149.83, r.stars[regulus].longitude);
}

static void test_invalid_parts_and_moieties(void)
{
    ChartResult r;
    char err[ASTRO_ERR_LEN];
    ChartInput unknown_part = {.jd_ut = 2451545.0, .optional_parts = 1u << 20};
    ChartInput default_bit = {.jd_ut = 2451545.0, .optional_parts = PART_BIT(PART_FORTUNE)};
    ChartInput zero_moiety = {.jd_ut = 2451545.0,
                              .custom_moieties = true,
                              .moieties = {7.5, 6, 3.5, 3.5, 3.75, 4.5, 0.0}};
    ChartInput nan_in = {.jd_ut = 2451545.0,
                         .custom_moieties = true,
                         .moieties = {7.5, 6, 3.5, NAN, 3.75, 4.5, 4.5}};
    ChartInput too_big = {.jd_ut = 2451545.0,
                          .custom_moieties = true,
                          .moieties = {7.5, 6, 3.5, 3.5, 3.75, 4.5, 15.01}};
    ChartInput custom_ok = {.jd_ut = 2451545.0,
                            .custom_moieties = true,
                            .moieties = {1, 1, 1, 1, 1, 1, 1}};

    TEST_ASSERT_EQUAL(ASTRO_ERR_INVALID_INPUT, astro_compute(&unknown_part, &r, err, sizeof err));
    TEST_ASSERT_EQUAL(ASTRO_ERR_INVALID_INPUT, astro_compute(&default_bit, &r, err, sizeof err));
    TEST_ASSERT_EQUAL(ASTRO_ERR_INVALID_INPUT, astro_compute(&zero_moiety, &r, err, sizeof err));
    TEST_ASSERT_EQUAL(ASTRO_ERR_INVALID_INPUT, astro_compute(&nan_in, &r, err, sizeof err));
    TEST_ASSERT_EQUAL(ASTRO_ERR_INVALID_INPUT, astro_compute(&too_big, &r, err, sizeof err));
    TEST_ASSERT_EQUAL(ASTRO_OK, astro_compute(&custom_ok, &r, err, sizeof err));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_aspect_orb_is_sum_of_moieties);
    RUN_TEST(test_aspect_across_aries_point);
    RUN_TEST(test_applying_and_separating);
    RUN_TEST(test_custom_moieties);
    RUN_TEST(test_parts_day_and_night);
    RUN_TEST(test_star_list);
    RUN_TEST(test_star_orbs);
    RUN_TEST(test_conjunctions);
    RUN_TEST(test_chart_includes_aspects_parts_stars);
    RUN_TEST(test_invalid_parts_and_moieties);
    return UNITY_END();
}
