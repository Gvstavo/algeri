/*
 * Dignidades essenciais, pontuação de Lilly e almuten (uso interno do
 * astro_core). Convenções em docs/decisions/0003.
 */
#ifndef ALGEDI_DIGNITIES_H
#define ALGEDI_DIGNITIES_H

#include <stdbool.h>

#include "astro_core.h"

/*
 * Todas as funções recebem longitudes eclípticas finitas. Para valor não
 * finito: senhores PLANET_NONE, dignidade zerada e almuten vazio (count 0).
 */

/* Senhores de cada dignidade no grau, para a seita dada. */
PointRulers dignity_rulers_at(double longitude, bool diurnal);

/* Dignidade e pontuação do planeta p na longitude dada (zerada se p é inválido). */
EssentialDignity dignity_of(Planet p, double longitude, bool diurnal);

/* Almuten do grau (empates incluídos). */
Almuten dignity_almuten(double longitude, bool diurnal);

/* Preenche dignidades, senhores e almutens de um mapa já calculado. */
void dignity_fill_chart(ChartResult *chart);

#endif /* ALGEDI_DIGNITIES_H */
