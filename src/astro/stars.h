/*
 * Conjunções de estrelas fixas com os pontos do mapa (uso interno do
 * astro_core). Convenções em docs/decisions/0004.
 */
#ifndef ALGEDI_STARS_H
#define ALGEDI_STARS_H

#include "astro_core.h"

/* Orbe permitida para a magnitude da estrela. */
double stars_orb_for(double magnitude);

/*
 * Preenche chart->star_conjunctions a partir de chart->stars e dos pontos do
 * mapa (planetas, ângulos, nodos, Fortuna). O vetor comporta o máximo teórico.
 */
void stars_find_conjunctions(ChartResult *chart);

#endif /* ALGEDI_STARS_H */
