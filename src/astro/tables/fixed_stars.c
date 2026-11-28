#include "fixed_stars.h"

/*
 * Ordenadas por longitude eclíptica (J2000). Magnitudes e posições vêm do
 * sefstars.txt via Swiss Ephemeris; aqui ficam só a identidade e as marcas.
 */
static const FixedStar stars[] = {
    {"Hamal", "alAri", false, false},
    {"Algol", "bePer", true, false},
    {"Alcyone", "etTau", true, false}, /* Plêiades */
    {"Aldebaran", "alTau", true, true},
    {"Rigel", "beOri", false, false},
    {"Capella", "alAur", true, false},
    {"Elnath", "beTau", false, false},
    {"Betelgeuse", "alOri", false, false},
    {"Alhena", "gaGem", false, false},
    {"Sirius", "alCMa", true, false},
    {"Canopus", "alCar", false, false},
    {"Adara", "epCMa", false, false},
    {"Pollux", "beGem", false, false},
    {"Procyon", "alCMi", true, false},
    {"Algieba", "ga-1Leo", false, false},
    {"Regulus", "alLeo", true, true},
    {"Alkaid", "etUMa", true, false},
    {"Algorab", "deCrv", true, false},
    {"Spica", "alVir", true, false},
    {"Arcturus", "alBoo", true, false},
    {"Mimosa", "beCru", false, false},
    {"Acrux", "alCru", false, false},
    {"Alphecca", "alCrB", true, false},
    {"Hadar", "beCen", false, false},
    {"Rigil Kentaurus", "alCen", false, false},
    {"Dschubba", "deSco", false, false},
    {"Antares", "alSco", true, true},
    {"Sabik", "etOph", false, false},
    {"Nunki", "siSgr", false, false},
    {"Vega", "alLyr", true, false},
    {"Altair", "alAql", false, false},
    {"Deneb Algedi", "deCap", true, false},
    {"Fomalhaut", "alPsA", false, true},
    {"Deneb", "alCyg", false, false},
    {"Achernar", "alEri", false, false},
};

_Static_assert(sizeof stars / sizeof stars[0] == ASTRO_STAR_COUNT,
               "ASTRO_STAR_COUNT deve ser o tamanho da lista curada");

const FixedStar *table_fixed_star(int i)
{
    return (i >= 0 && i < ASTRO_STAR_COUNT) ? &stars[i] : NULL;
}

const char *astro_star_name(int star)
{
    const FixedStar *s = table_fixed_star(star);
    return s ? s->name : NULL;
}

bool astro_star_is_behenian(int star)
{
    const FixedStar *s = table_fixed_star(star);
    return s && s->behenian;
}

bool astro_star_is_royal(int star)
{
    const FixedStar *s = table_fixed_star(star);
    return s && s->royal;
}
