/*
 * Tabelas de dignidades essenciais (domicílio, exaltação, triplicidade de
 * Ptolomeu/Lilly, termos egípcios, faces caldeias e decanos por triplicidade).
 * Funções puras, sem estado. Fontes e convenções: docs/decisions/0003.
 *
 * Signos são índices 0..11 (Áries..Peixes); longitudes são eclípticas em graus.
 */
#ifndef ALGEDI_DIGNITY_TABLES_H
#define ALGEDI_DIGNITY_TABLES_H

#include <stdbool.h>

#include "astro_core.h"

typedef enum {
    ELEMENT_FIRE,
    ELEMENT_EARTH,
    ELEMENT_AIR,
    ELEMENT_WATER,
} Element;

/*
 * Signo (0..11) e grau dentro do signo de uma longitude. Devolve false para
 * valor não finito. Todas as funções abaixo que recebem longitude usam esta
 * divisão e devolvem PLANET_NONE para longitude não finita.
 */
bool table_split(double longitude, int *sign, double *degree);

Element table_element_of(int sign);

/* Senhor de domicílio do signo. */
Planet table_domicile_ruler(int sign);

/* Planeta exaltado no signo, ou PLANET_NONE. */
Planet table_exaltation_ruler(int sign);

/* Signo de exaltação do planeta (0..11) e grau dentro do signo. */
int table_exaltation_sign(Planet p);
double table_exaltation_degree(Planet p);

/* Casa do júbilo do planeta (1..12), ou 0 se p é inválido (decisão 0019). */
int table_joy_house(Planet p);

/* Regente de triplicidade do signo para a seita (Ptolomeu/Lilly). */
Planet table_triplicity_ruler(int sign, bool diurnal);

/* Senhor do termo egípcio na longitude. */
Planet table_term_ruler(double longitude);

/* Senhor da face (ordem caldeia) na longitude. */
Planet table_face_ruler(double longitude);

/* Senhor do decano (regência por triplicidade) na longitude. */
Planet table_decan_ruler(double longitude);

/* Fim (grau dentro do signo, exclusivo) do termo n (0..4) do signo. */
int table_term_end(int sign, int n);

/* Senhor do termo n (0..4) do signo. */
Planet table_term_planet(int sign, int n);

#endif /* ALGEDI_DIGNITY_TABLES_H */
