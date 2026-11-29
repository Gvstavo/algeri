/*
 * chart_json: serializa o ChartResult no formato Chart de docs/api.md. Usado
 * pelo astro_cli e pelo servidor, para as fixtures valerem para a API.
 */
#ifndef ALGEDI_CHART_JSON_H
#define ALGEDI_CHART_JSON_H

#include "astro_core.h"
#include "cJSON.h"

/* Objeto JSON novo (o chamador libera com cJSON_Delete); NULL sem memória. */
cJSON *chart_json(const ChartInput *in, const ChartResult *r);

/* Id da API de um planeta ("sun"...; NULL fora da faixa). */
const char *chart_planet_id(int planet);

/* Id da API de uma parte ("fortune", "eros"...; NULL fora da faixa). */
const char *chart_part_id(int part);

/* Parte a partir do id da API ("fortune", "eros"...); -1 se não há. */
int chart_part_from_id(const char *id, size_t len);

#endif /* ALGEDI_CHART_JSON_H */
