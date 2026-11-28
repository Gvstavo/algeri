#include "parts.h"

/* Lote: de dia ASC + plus − minus; à noite ASC + minus − plus. */
static double lot(double asc, double plus, double minus, bool diurnal)
{
    return astro_normalize(diurnal ? asc + plus - minus : asc + minus - plus);
}

unsigned parts_compute(double asc, const BodyPosition planets[PLANET_COUNT], bool diurnal,
                       unsigned optional, double out[PART_COUNT])
{
    double sun = planets[PLANET_SUN].longitude;
    double moon = planets[PLANET_MOON].longitude;
    double fortune = lot(asc, moon, sun, diurnal);
    double spirit = lot(asc, sun, moon, diurnal);
    unsigned present = PARTS_DEFAULT;

    out[PART_FORTUNE] = fortune;
    out[PART_SPIRIT] = spirit;

    /* Lotes herméticos de Paulo Alexandrino. */
    const struct {
        Part part;
        double plus;
        double minus;
    } optional_lots[] = {
        {PART_EROS, planets[PLANET_VENUS].longitude, spirit},
        {PART_NECESSITY, fortune, planets[PLANET_MERCURY].longitude},
        {PART_COURAGE, fortune, planets[PLANET_MARS].longitude},
        {PART_VICTORY, planets[PLANET_JUPITER].longitude, spirit},
        {PART_NEMESIS, fortune, planets[PLANET_SATURN].longitude},
    };
    for (unsigned i = 0; i < sizeof optional_lots / sizeof optional_lots[0]; i++) {
        Part p = optional_lots[i].part;
        if (optional & PART_BIT(p)) {
            out[p] = lot(asc, optional_lots[i].plus, optional_lots[i].minus, diurnal);
            present |= PART_BIT(p);
        }
    }
    return present;
}
