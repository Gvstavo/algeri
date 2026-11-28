/*
 * Lista curada de estrelas fixas (decisão 0004): behenianas, reais, todas até
 * magnitude 1,5 e as de magnitude até 2,5 perto da eclíptica (|β| <= 10°).
 */
#ifndef ALGEDI_FIXED_STARS_H
#define ALGEDI_FIXED_STARS_H

#include <stdbool.h>

#include "astro_core.h"

typedef struct {
    const char *name;         /* nome tradicional (exibição) */
    const char *nomenclature; /* designação de Bayer no sefstars.txt (ex.: "alTau") */
    bool behenian;
    bool royal;
} FixedStar;

/* Estrela i (0..ASTRO_STAR_COUNT-1), ou NULL se o índice é inválido. */
const FixedStar *table_fixed_star(int i);

/* Magnitude a partir da qual a estrela é de 1ª magnitude, e as orbes. */
#define STAR_FIRST_MAGNITUDE 1.5
#define STAR_ORB_FIRST_MAGNITUDE 1.5
#define STAR_ORB_DEFAULT 1.0

#endif /* ALGEDI_FIXED_STARS_H */
