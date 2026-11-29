/*
 * Importação do GeoNames para o geo.db (decisão 0005).
 */
#ifndef ALGEDI_GEONAMES_IMPORT_H
#define ALGEDI_GEONAMES_IMPORT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

typedef struct {
    long countries;
    long admin1;
    long cities;
    long skipped; /* linhas descartadas por estarem malformadas */
} GeonamesStats;

/*
 * Lê os três arquivos e grava o banco em out_path (via out_path.tmp e
 * rename). Devolve false em erro, com a mensagem em err (err_len bytes).
 */
bool geonames_import(FILE *cities, FILE *admin1, FILE *countries, const char *out_path,
                     GeonamesStats *stats, char *err, size_t err_len);

#endif /* ALGEDI_GEONAMES_IMPORT_H */
