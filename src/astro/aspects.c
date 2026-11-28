#include "aspects.h"

#include <math.h>

static const double angles[ASPECT_TYPE_COUNT] = {0.0, 60.0, 90.0, 120.0, 180.0};

/* Diferença angular com sinal, em (-180, 180]. */
static double signed_separation(double a, double b)
{
    double d = astro_normalize(a - b);
    return d > 180.0 ? d - 360.0 : d;
}

int aspects_compute(const BodyPosition planets[PLANET_COUNT],
                    const double moieties[PLANET_COUNT], Aspect out[ASTRO_MAX_ASPECTS])
{
    int count = 0;

    for (int i = 0; i < PLANET_COUNT; i++) {
        for (int j = i + 1; j < PLANET_COUNT; j++) {
            double diff = signed_separation(planets[i].longitude, planets[j].longitude);
            double separation = fabs(diff); /* [0, 180] */
            /* Variação da separação por dia (derivada de |diff|). */
            double rate = (diff >= 0.0 ? 1.0 : -1.0) * (planets[i].speed - planets[j].speed);
            double allowed = moieties[i] + moieties[j];

            int best = -1;
            double best_offset = 0.0;
            for (int t = 0; t < ASPECT_TYPE_COUNT; t++) {
                double offset = separation - angles[t];
                if (fabs(offset) <= allowed && (best < 0 || fabs(offset) < fabs(best_offset))) {
                    best = t;
                    best_offset = offset;
                }
            }
            if (best < 0) {
                continue;
            }
            /* Aplicativo quando |offset| diminui: offset e rate com sinais opostos. */
            out[count++] = (Aspect){
                .first = (Planet)i,
                .second = (Planet)j,
                .type = (AspectType)best,
                .orb = fabs(best_offset),
                .applying = best_offset * rate < 0.0,
            };
        }
    }
    return count;
}
