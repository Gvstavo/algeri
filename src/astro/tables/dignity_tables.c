#include "dignity_tables.h"

#include <math.h>

#define SU PLANET_SUN
#define MO PLANET_MOON
#define ME PLANET_MERCURY
#define VE PLANET_VENUS
#define MA PLANET_MARS
#define JU PLANET_JUPITER
#define SA PLANET_SATURN

/* Domicílios: Áries..Peixes. */
static const Planet domicile[12] = {
    MA, VE, ME, MO, SU, ME, VE, MA, JU, SA, SA, JU,
};

/* Exaltações: signo e grau, por planeta (ordem do enum Planet). */
static const int exaltation_sign[PLANET_COUNT] = {
    0,  /* Sol: Áries */
    1,  /* Lua: Touro */
    5,  /* Mercúrio: Virgem */
    11, /* Vênus: Peixes */
    9,  /* Marte: Capricórnio */
    3,  /* Júpiter: Câncer */
    6,  /* Saturno: Libra */
};
static const double exaltation_degree[PLANET_COUNT] = {19, 3, 15, 27, 28, 15, 21};

/* Júbilos: casa (1..12) de cada planeta (ordem do enum Planet). */
static const int joy_house[PLANET_COUNT] = {9, 3, 1, 5, 6, 11, 12};

/* Triplicidade (Ptolomeu/Lilly): regente diurno e noturno por elemento. */
static const Planet triplicity[4][2] = {
    [ELEMENT_FIRE] = {SU, JU},
    [ELEMENT_EARTH] = {VE, MO},
    [ELEMENT_AIR] = {SA, ME},
    [ELEMENT_WATER] = {MA, MA},
};

/* Termos egípcios: senhor e grau final (exclusivo) de cada termo. */
typedef struct {
    Planet planet;
    int end;
} Term;

static const Term terms[12][5] = {
    {{JU, 6}, {VE, 12}, {ME, 20}, {MA, 25}, {SA, 30}}, /* Áries */
    {{VE, 8}, {ME, 14}, {JU, 22}, {SA, 27}, {MA, 30}}, /* Touro */
    {{ME, 6}, {JU, 12}, {VE, 17}, {MA, 24}, {SA, 30}}, /* Gêmeos */
    {{MA, 7}, {VE, 13}, {ME, 19}, {JU, 26}, {SA, 30}}, /* Câncer */
    {{JU, 6}, {VE, 11}, {SA, 18}, {ME, 24}, {MA, 30}}, /* Leão */
    {{ME, 7}, {VE, 17}, {JU, 21}, {MA, 28}, {SA, 30}}, /* Virgem */
    {{SA, 6}, {ME, 14}, {JU, 21}, {VE, 28}, {MA, 30}}, /* Libra */
    {{MA, 7}, {VE, 11}, {ME, 19}, {JU, 24}, {SA, 30}}, /* Escorpião */
    {{JU, 12}, {VE, 17}, {ME, 21}, {SA, 26}, {MA, 30}}, /* Sagitário */
    {{ME, 7}, {JU, 14}, {VE, 22}, {SA, 26}, {MA, 30}}, /* Capricórnio */
    {{ME, 7}, {VE, 13}, {JU, 20}, {MA, 25}, {SA, 30}}, /* Aquário */
    {{VE, 12}, {JU, 16}, {ME, 19}, {MA, 28}, {SA, 30}}, /* Peixes */
};

/* Ordem caldeia; a primeira face de Áries é de Marte (índice 2). */
static const Planet chaldean[7] = {SA, JU, MA, SU, VE, ME, MO};
#define FIRST_FACE_OFFSET 2

static int clamp_sign(int sign)
{
    return ((sign % 12) + 12) % 12;
}

bool table_split(double longitude, int *sign, double *degree)
{
    if (!isfinite(longitude)) {
        return false;
    }
    double lon = astro_normalize(longitude);
    int s = (int)(lon / 30.0);
    if (s > 11) { /* proteção contra arredondamento */
        s = 11;
    }
    *sign = s;
    *degree = lon - 30.0 * s;
    return true;
}

/* Signo e terço do signo (0..2), comum a faces e decanos. */
static bool split_decan(double longitude, int *sign, int *part)
{
    double degree;
    if (!table_split(longitude, sign, &degree)) {
        return false;
    }
    int t = (int)(degree / 10.0);
    *part = t > 2 ? 2 : t;
    return true;
}

Element table_element_of(int sign)
{
    return (Element)(clamp_sign(sign) % 4);
}

Planet table_domicile_ruler(int sign)
{
    return domicile[clamp_sign(sign)];
}

Planet table_exaltation_ruler(int sign)
{
    int s = clamp_sign(sign);
    for (int p = 0; p < PLANET_COUNT; p++) {
        if (exaltation_sign[p] == s) {
            return (Planet)p;
        }
    }
    return PLANET_NONE;
}

int table_exaltation_sign(Planet p)
{
    return planet_is_valid(p) ? exaltation_sign[p] : -1;
}

double table_exaltation_degree(Planet p)
{
    return planet_is_valid(p) ? exaltation_degree[p] : -1.0;
}

int table_joy_house(Planet p)
{
    return planet_is_valid(p) ? joy_house[p] : 0;
}

Planet table_triplicity_ruler(int sign, bool diurnal)
{
    return triplicity[table_element_of(sign)][diurnal ? 0 : 1];
}

Planet table_term_ruler(double longitude)
{
    int sign;
    double degree;
    if (!table_split(longitude, &sign, &degree)) {
        return PLANET_NONE;
    }
    for (int n = 0; n < 5; n++) {
        if (degree < terms[sign][n].end) {
            return terms[sign][n].planet;
        }
    }
    return terms[sign][4].planet;
}

int table_term_end(int sign, int n)
{
    return (n >= 0 && n < 5) ? terms[clamp_sign(sign)][n].end : -1;
}

Planet table_term_planet(int sign, int n)
{
    return (n >= 0 && n < 5) ? terms[clamp_sign(sign)][n].planet : PLANET_NONE;
}

Planet table_face_ruler(double longitude)
{
    int sign, part;
    if (!split_decan(longitude, &sign, &part)) {
        return PLANET_NONE;
    }
    int face = sign * 3 + part; /* 0..35 */
    return chaldean[(face + FIRST_FACE_OFFSET) % 7];
}

Planet table_decan_ruler(double longitude)
{
    int sign, part;
    if (!split_decan(longitude, &sign, &part)) {
        return PLANET_NONE;
    }
    /* Decano n: senhor do signo n-ésimo da mesma triplicidade (passos de 120°). */
    return domicile[(sign + 4 * part) % 12];
}
