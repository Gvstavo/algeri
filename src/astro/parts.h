/*
 * Partes (lotes) helenísticas (uso interno do astro_core). Fórmulas diurnas
 * com inversão noturna; opcionais pelos lotes herméticos de Paulo
 * Alexandrino. Convenções em docs/decisions/0004.
 */
#ifndef ALGEDI_PARTS_H
#define ALGEDI_PARTS_H

#include <stdbool.h>

#include "astro_core.h"

/*
 * Calcula Fortuna, Espírito e as partes opcionais pedidas (PART_BIT()).
 * Escreve as longitudes em out[PART_COUNT] e devolve a máscara das partes
 * calculadas.
 */
unsigned parts_compute(double asc, const BodyPosition planets[PLANET_COUNT], bool diurnal,
                       unsigned optional, double out[PART_COUNT]);

#endif /* ALGEDI_PARTS_H */
