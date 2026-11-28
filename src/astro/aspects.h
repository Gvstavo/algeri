/*
 * Aspectos ptolomaicos entre os 7 planetas (uso interno do astro_core).
 * Orbe = soma das moieties; aplicativo/separativo pela variação da orbe.
 * Convenções em docs/decisions/0004.
 */
#ifndef ALGEDI_ASPECTS_H
#define ALGEDI_ASPECTS_H

#include "astro_core.h"

/*
 * Calcula os aspectos entre os pares de planetas. moieties tem PLANET_COUNT
 * valores. out tem ASTRO_MAX_ASPECTS posições; devolve quantos foram escritos.
 */
int aspects_compute(const BodyPosition planets[PLANET_COUNT],
                    const double moieties[PLANET_COUNT], Aspect out[ASTRO_MAX_ASPECTS]);

#endif /* ALGEDI_ASPECTS_H */
