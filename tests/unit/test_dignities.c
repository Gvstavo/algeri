/*
 * Testes das tabelas de dignidades, da pontuação de Lilly e do almuten
 * (fatia 2b). Convenções: docs/decisions/0003.
 */
#include <math.h>

#include "dignities.h"
#include "tables/dignity_tables.h"
#include "unity.h"

void setUp(void) {}
void tearDown(void) {}

/* Longitude de um grau dentro de um signo (0 = Áries). */
static double at(int sign, double degree)
{
    return sign * 30.0 + degree;
}

enum { ARIES, TAURUS, GEMINI, CANCER, LEO, VIRGO, LIBRA, SCORPIO, SAGITTARIUS,
       CAPRICORN, AQUARIUS, PISCES };

/* --- Tabelas ------------------------------------------------------------- */

static void test_domiciles_and_detriments(void)
{
    const Planet expected[12] = {
        PLANET_MARS, PLANET_VENUS, PLANET_MERCURY, PLANET_MOON, PLANET_SUN, PLANET_MERCURY,
        PLANET_VENUS, PLANET_MARS, PLANET_JUPITER, PLANET_SATURN, PLANET_SATURN, PLANET_JUPITER,
    };
    for (int s = 0; s < 12; s++) {
        TEST_ASSERT_EQUAL(expected[s], table_domicile_ruler(s));
    }
    /* Sol em Aquário e Lua em Capricórnio estão em exílio. */
    TEST_ASSERT_TRUE(dignity_of(PLANET_SUN, at(AQUARIUS, 10), true).detriment);
    TEST_ASSERT_TRUE(dignity_of(PLANET_MOON, at(CAPRICORN, 10), true).detriment);
}

static void test_exaltations(void)
{
    TEST_ASSERT_EQUAL(PLANET_SUN, table_exaltation_ruler(ARIES));
    TEST_ASSERT_EQUAL(PLANET_MOON, table_exaltation_ruler(TAURUS));
    TEST_ASSERT_EQUAL(PLANET_MERCURY, table_exaltation_ruler(VIRGO));
    TEST_ASSERT_EQUAL(PLANET_VENUS, table_exaltation_ruler(PISCES));
    TEST_ASSERT_EQUAL(PLANET_MARS, table_exaltation_ruler(CAPRICORN));
    TEST_ASSERT_EQUAL(PLANET_JUPITER, table_exaltation_ruler(CANCER));
    TEST_ASSERT_EQUAL(PLANET_SATURN, table_exaltation_ruler(LIBRA));
    TEST_ASSERT_EQUAL(PLANET_NONE, table_exaltation_ruler(GEMINI));
    TEST_ASSERT_EQUAL_DOUBLE(19.0, table_exaltation_degree(PLANET_SUN));
    TEST_ASSERT_EQUAL_DOUBLE(28.0, table_exaltation_degree(PLANET_MARS));
}

static void test_triplicities(void)
{
    TEST_ASSERT_EQUAL(PLANET_SUN, table_triplicity_ruler(LEO, true));
    TEST_ASSERT_EQUAL(PLANET_JUPITER, table_triplicity_ruler(SAGITTARIUS, false));
    TEST_ASSERT_EQUAL(PLANET_VENUS, table_triplicity_ruler(VIRGO, true));
    TEST_ASSERT_EQUAL(PLANET_MOON, table_triplicity_ruler(CAPRICORN, false));
    TEST_ASSERT_EQUAL(PLANET_SATURN, table_triplicity_ruler(AQUARIUS, true));
    TEST_ASSERT_EQUAL(PLANET_MERCURY, table_triplicity_ruler(GEMINI, false));
    TEST_ASSERT_EQUAL(PLANET_MARS, table_triplicity_ruler(SCORPIO, true));
    TEST_ASSERT_EQUAL(PLANET_MARS, table_triplicity_ruler(PISCES, false));
}

static void test_egyptian_terms_structure(void)
{
    /* Anos menores: soma dos graus de termo de cada planeta no zodíaco. */
    int years[PLANET_COUNT] = {0};
    for (int s = 0; s < 12; s++) {
        int start = 0;
        for (int n = 0; n < 5; n++) {
            int end = table_term_end(s, n);
            TEST_ASSERT_TRUE(end > start);
            years[table_term_planet(s, n)] += end - start;
            start = end;
        }
        TEST_ASSERT_EQUAL_INT(30, start);
    }
    TEST_ASSERT_EQUAL_INT(0, years[PLANET_SUN]);
    TEST_ASSERT_EQUAL_INT(0, years[PLANET_MOON]);
    TEST_ASSERT_EQUAL_INT(57, years[PLANET_SATURN]);
    TEST_ASSERT_EQUAL_INT(79, years[PLANET_JUPITER]);
    TEST_ASSERT_EQUAL_INT(66, years[PLANET_MARS]);
    TEST_ASSERT_EQUAL_INT(82, years[PLANET_VENUS]);
    TEST_ASSERT_EQUAL_INT(76, years[PLANET_MERCURY]);
}

static void test_term_boundaries(void)
{
    /* Áries: Júpiter 0–6, Vênus 6–12. O limite pertence ao termo seguinte. */
    TEST_ASSERT_EQUAL(PLANET_JUPITER, table_term_ruler(at(ARIES, 5.999)));
    TEST_ASSERT_EQUAL(PLANET_VENUS, table_term_ruler(at(ARIES, 6.0)));
    TEST_ASSERT_EQUAL(PLANET_SATURN, table_term_ruler(at(PISCES, 29.999)));
    TEST_ASSERT_EQUAL(PLANET_JUPITER, table_term_ruler(at(SAGITTARIUS, 0.0)));
}

static void test_faces_chaldean(void)
{
    TEST_ASSERT_EQUAL(PLANET_MARS, table_face_ruler(at(ARIES, 5)));
    TEST_ASSERT_EQUAL(PLANET_SUN, table_face_ruler(at(ARIES, 15)));
    TEST_ASSERT_EQUAL(PLANET_VENUS, table_face_ruler(at(ARIES, 25)));
    TEST_ASSERT_EQUAL(PLANET_MERCURY, table_face_ruler(at(TAURUS, 5)));
    TEST_ASSERT_EQUAL(PLANET_MOON, table_face_ruler(at(TAURUS, 15)));
    TEST_ASSERT_EQUAL(PLANET_SATURN, table_face_ruler(at(TAURUS, 25)));
    /* A última face de Peixes volta a Marte (36 faces, ciclo de 7). */
    TEST_ASSERT_EQUAL(PLANET_MARS, table_face_ruler(at(PISCES, 25)));
}

static void test_decans_by_triplicity(void)
{
    TEST_ASSERT_EQUAL(PLANET_MARS, table_decan_ruler(at(ARIES, 5)));
    TEST_ASSERT_EQUAL(PLANET_SUN, table_decan_ruler(at(ARIES, 15)));
    TEST_ASSERT_EQUAL(PLANET_JUPITER, table_decan_ruler(at(ARIES, 25)));
    TEST_ASSERT_EQUAL(PLANET_VENUS, table_decan_ruler(at(TAURUS, 5)));
    TEST_ASSERT_EQUAL(PLANET_MERCURY, table_decan_ruler(at(TAURUS, 15)));
    TEST_ASSERT_EQUAL(PLANET_SATURN, table_decan_ruler(at(TAURUS, 25)));
    /* Decano e face são distintos: Áries 10–20 tem face do Sol e decano do Sol,
       mas Áries 20–30 tem face de Vênus e decano de Júpiter. */
    TEST_ASSERT_NOT_EQUAL(table_face_ruler(at(ARIES, 25)), table_decan_ruler(at(ARIES, 25)));
}

/* --- Pontuação de Lilly -------------------------------------------------- */

static void test_score_sun_exalted_by_day_and_night(void)
{
    /* Sol 19° Áries: exaltação 4 + face 1; de dia também triplicidade 3. */
    EssentialDignity day = dignity_of(PLANET_SUN, at(ARIES, 19), true);
    EssentialDignity night = dignity_of(PLANET_SUN, at(ARIES, 19), false);
    TEST_ASSERT_TRUE(day.exaltation && day.face && day.triplicity);
    TEST_ASSERT_EQUAL_INT(8, day.score);
    TEST_ASSERT_FALSE(night.triplicity);
    TEST_ASSERT_EQUAL_INT(5, night.score);
}

static void test_score_mercury_domicile_and_exaltation(void)
{
    /* Mercúrio 16° Virgem, de dia: domicílio 5 + exaltação 4; o termo é de
       Vênus (7–17) e a face também (10–20). */
    EssentialDignity d = dignity_of(PLANET_MERCURY, at(VIRGO, 16), true);
    TEST_ASSERT_TRUE(d.domicile && d.exaltation);
    TEST_ASSERT_FALSE(d.term || d.face || d.triplicity);
    TEST_ASSERT_EQUAL_INT(9, d.score);
}

static void test_detriment_is_not_peregrine(void)
{
    /* Vênus 3° Áries: exílio, fora dos próprios termos (Júpiter) e face (Marte).
       Decisão 0003: só o exílio conta (−5), sem somar peregrino. */
    EssentialDignity d = dignity_of(PLANET_VENUS, at(ARIES, 3), true);
    TEST_ASSERT_TRUE(d.detriment);
    TEST_ASSERT_FALSE(d.peregrine);
    TEST_ASSERT_EQUAL_INT(-5, d.score);
}

static void test_fall(void)
{
    /* Saturno 1° Áries: queda (−4); termo de Júpiter, face de Marte. */
    EssentialDignity d = dignity_of(PLANET_SATURN, at(ARIES, 1), false);
    TEST_ASSERT_TRUE(d.fall);
    TEST_ASSERT_FALSE(d.peregrine);
    TEST_ASSERT_EQUAL_INT(-4, d.score);
}

static void test_debility_with_dignity(void)
{
    /* Vênus 8° Áries: exílio −5, mas no próprio termo (Vênus 6–12) +2 = −3. */
    EssentialDignity d = dignity_of(PLANET_VENUS, at(ARIES, 8), true);
    TEST_ASSERT_TRUE(d.detriment && d.term);
    TEST_ASSERT_EQUAL_INT(-3, d.score);
}

static void test_peregrine(void)
{
    /* Marte 25° Gêmeos, de noite: sem dignidade (termo de Saturno, face do Sol)
       e sem debilidade. */
    EssentialDignity d = dignity_of(PLANET_MARS, at(GEMINI, 25), false);
    TEST_ASSERT_TRUE(d.peregrine);
    TEST_ASSERT_EQUAL_INT(-5, d.score);
}

/* --- Almuten ------------------------------------------------------------- */

static void test_almuten_single_winner(void)
{
    /* 15° Leão, de dia: Sol domicílio 5 + triplicidade 3 = 8; Saturno termo 2;
       Júpiter face 1. */
    Almuten a = dignity_almuten(at(LEO, 15), true);
    TEST_ASSERT_EQUAL_INT(1, a.count);
    TEST_ASSERT_EQUAL(PLANET_SUN, a.planets[0]);
    TEST_ASSERT_EQUAL_INT(8, a.score);
}

static void test_almuten_ties_are_all_listed(void)
{
    /* Varre o zodíaco em passos de 1°: todo empate lista planetas distintos,
       cada um com a soma máxima recalculada a partir dos senhores. */
    int ties = 0;
    for (int deg = 0; deg < 360; deg++) {
        double lon = deg + 0.5;
        for (int sect = 0; sect < 2; sect++) {
            Almuten a = dignity_almuten(lon, sect == 0);
            PointRulers r = dignity_rulers_at(lon, sect == 0);
            TEST_ASSERT_TRUE(a.count >= 1);
            for (int i = 0; i < a.count; i++) {
                Planet p = a.planets[i];
                int sum = (r.domicile == p ? 5 : 0) + (r.exaltation == p ? 4 : 0) +
                          (r.triplicity == p ? 3 : 0) + (r.term == p ? 2 : 0) +
                          (r.face == p ? 1 : 0);
                TEST_ASSERT_EQUAL_INT(a.score, sum);
                if (i > 0) {
                    TEST_ASSERT_TRUE(a.planets[i] > a.planets[i - 1]);
                }
            }
            ties += a.count > 1;
        }
    }
    /* Existem empates (ex.: domicílio 5 contra exaltação 4 + face 1). */
    TEST_ASSERT_TRUE(ties > 0);
}

/* --- Entradas inválidas ------------------------------------------------- */

static void test_non_finite_longitudes(void)
{
    const double bad[] = {NAN, INFINITY, -INFINITY};
    for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        PointRulers r = dignity_rulers_at(bad[i], true);
        TEST_ASSERT_EQUAL(PLANET_NONE, r.domicile);
        TEST_ASSERT_EQUAL(PLANET_NONE, r.term);
        TEST_ASSERT_EQUAL(PLANET_NONE, r.face);
        TEST_ASSERT_EQUAL(PLANET_NONE, r.decan);
        TEST_ASSERT_EQUAL(PLANET_NONE, table_term_ruler(bad[i]));
        TEST_ASSERT_EQUAL(PLANET_NONE, table_face_ruler(bad[i]));
        TEST_ASSERT_EQUAL(PLANET_NONE, table_decan_ruler(bad[i]));

        EssentialDignity d = dignity_of(PLANET_SUN, bad[i], true);
        TEST_ASSERT_EQUAL_INT(0, d.score);
        TEST_ASSERT_FALSE(d.peregrine);

        Almuten a = dignity_almuten(bad[i], false);
        TEST_ASSERT_EQUAL_INT(0, a.count);
    }
    /* −0,0 é uma longitude válida (0° Áries). */
    TEST_ASSERT_EQUAL(PLANET_MARS, dignity_rulers_at(-0.0, true).domicile);
}

static void test_invalid_planet(void)
{
    /* PLANET_NONE em Gêmeos (sem exaltado) não pode ganhar exaltação. */
    EssentialDignity d = dignity_of(PLANET_NONE, at(GEMINI, 10), true);
    TEST_ASSERT_FALSE(d.exaltation);
    TEST_ASSERT_EQUAL_INT(0, d.score);
    TEST_ASSERT_EQUAL_INT(0, dignity_of(PLANET_COUNT, at(ARIES, 10), true).score);
}

/* --- Júbilos e casas (decisão 0019) ------------------------------------ */

static void test_joy_houses(void)
{
    const int expected[PLANET_COUNT] = {9, 3, 1, 5, 6, 11, 12};
    for (int p = 0; p < PLANET_COUNT; p++) {
        TEST_ASSERT_EQUAL_INT(expected[p], table_joy_house((Planet)p));
    }
    TEST_ASSERT_EQUAL_INT(0, table_joy_house(PLANET_NONE));
}

static void test_house_of(void)
{
    /* Casas iguais a partir de 350° (a casa 1 cruza 0° Áries). */
    double cusps[12];
    for (int h = 0; h < 12; h++) {
        cusps[h] = fmod(350.0 + 30.0 * h, 360.0);
    }
    TEST_ASSERT_EQUAL_INT(1, dignity_house_of(350.0, cusps));
    TEST_ASSERT_EQUAL_INT(1, dignity_house_of(5.0, cusps));
    TEST_ASSERT_EQUAL_INT(2, dignity_house_of(20.0, cusps));
    TEST_ASSERT_EQUAL_INT(12, dignity_house_of(349.9, cusps));
    TEST_ASSERT_EQUAL_INT(0, dignity_house_of(NAN, cusps));

    /* Casas desiguais: a cúspide é o início (inclusivo) da casa. */
    const double unequal[12] = {10, 40, 75, 100, 130, 160, 190, 220, 255, 280, 310, 340};
    TEST_ASSERT_EQUAL_INT(3, dignity_house_of(75.0, unequal));
    TEST_ASSERT_EQUAL_INT(2, dignity_house_of(74.9, unequal));
    TEST_ASSERT_EQUAL_INT(12, dignity_house_of(5.0, unequal));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_domiciles_and_detriments);
    RUN_TEST(test_exaltations);
    RUN_TEST(test_triplicities);
    RUN_TEST(test_egyptian_terms_structure);
    RUN_TEST(test_term_boundaries);
    RUN_TEST(test_faces_chaldean);
    RUN_TEST(test_decans_by_triplicity);
    RUN_TEST(test_score_sun_exalted_by_day_and_night);
    RUN_TEST(test_score_mercury_domicile_and_exaltation);
    RUN_TEST(test_detriment_is_not_peregrine);
    RUN_TEST(test_fall);
    RUN_TEST(test_debility_with_dignity);
    RUN_TEST(test_peregrine);
    RUN_TEST(test_almuten_single_winner);
    RUN_TEST(test_almuten_ties_are_all_listed);
    RUN_TEST(test_non_finite_longitudes);
    RUN_TEST(test_invalid_planet);
    RUN_TEST(test_joy_houses);
    RUN_TEST(test_house_of);
    return UNITY_END();
}
