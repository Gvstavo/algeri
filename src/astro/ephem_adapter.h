/*
 * ephem_adapter: único ponto de acesso à Swiss Ephemeris.
 *
 * A Swiss Ephemeris é compilada com TLSOFF: seu estado (caminho das
 * efemérides, arquivos abertos, caches) é global ao processo. Toda chamada
 * passa por aqui, sob um mutex. Uso interno do astro_core.
 *
 * Protocolo: ephem_acquire() → chamadas ephem_calc_body()/ephem_houses() →
 * ephem_release(). As funções de cálculo exigem o mutex adquirido.
 */
#ifndef ALGEDI_EPHEM_ADAPTER_H
#define ALGEDI_EPHEM_ADAPTER_H

#include <stdbool.h>
#include <stddef.h>

/*
 * Maior caminho aceito por swe_set_ephe_path (AS_MAXCH - 1 - 13, em
 * sweph.c); acima disso a biblioteca troca o caminho pelo padrão sem avisar.
 * Conferido com _Static_assert em ephem_adapter.c.
 */
#define EPHEM_PATH_MAX 242

/* Corpos calculáveis, independentes dos códigos SE_* da biblioteca. */
typedef enum {
    EPHEM_SUN,
    EPHEM_MOON,
    EPHEM_MERCURY,
    EPHEM_VENUS,
    EPHEM_MARS,
    EPHEM_JUPITER,
    EPHEM_SATURN,
    EPHEM_TRUE_NODE,
    EPHEM_MEAN_NODE,
    EPHEM_BODY_COUNT
} EphemBody;

/*
 * Define a pasta das efemérides e confere que os arquivos podem ser lidos
 * (cálculo de sondagem do Sol e da Lua). Exige caminho absoluto, de uma só
 * pasta (sem ':' nem ';', que a biblioteca trataria como lista), com no
 * máximo EPHEM_PATH_MAX bytes, e a variável de ambiente SE_EPHE_PATH não
 * definida (ela teria prioridade sobre o caminho). Em qualquer falha o
 * adaptador fica não inicializado e err recebe o motivo.
 */
bool ephem_init(const char *ephe_path, char *err, size_t err_len);

/* Fecha arquivos, libera caches e marca o adaptador como não inicializado. */
void ephem_shutdown(void);

/* Versão da Swiss Ephemeris compilada. */
const char *ephem_version(void);

/*
 * Adquire o mutex. Devolve false (sem o mutex) se o adaptador não estiver
 * inicializado.
 */
bool ephem_acquire(void);

/* Libera o mutex adquirido por ephem_acquire(). */
void ephem_release(void);

/*
 * Posição geocêntrica aparente de um corpo.
 * xx recebe longitude, latitude, distância e as três velocidades. Se a
 * biblioteca não usar os arquivos da Swiss Ephemeris, devolve false.
 * Exige o mutex adquirido.
 */
bool ephem_calc_body(double jd_ut, EphemBody body, double xx[6], char *err, size_t err_len);

/*
 * Cúspides e ângulos no sistema hsys ('P' Placidus, 'E' Iguais).
 * cusps tem 13 posições (índices 1..12); ascmc tem 10 (0 = ASC, 1 = MC).
 * Devolve false quando o sistema não pode ser calculado nesta latitude.
 * Exige o mutex adquirido.
 */
bool ephem_houses(double jd_ut, double lat, double lon, char hsys,
                  double cusps[13], double ascmc[10], char *err, size_t err_len);

/*
 * Posição aparente de uma estrela fixa do sefstars.txt, pela designação de
 * Bayer (ex.: "alTau"). Exige o mutex adquirido.
 */
bool ephem_fixed_star(double jd_ut, const char *nomenclature, double xx[6], char *err,
                      size_t err_len);

/* Magnitude de catálogo da estrela. Exige o mutex adquirido. */
bool ephem_fixed_star_magnitude(const char *nomenclature, double *magnitude, char *err,
                                size_t err_len);

/* Dia juliano (UT, gregoriano). Cálculo puro: dispensa o mutex. */
double ephem_julday(int year, int month, int day, double hour_ut);

/* Escreve message em err (se houver buffer). Uso interno do astro_core. */
void ephem_set_error(char *err, size_t err_len, const char *message);

#endif /* ALGEDI_EPHEM_ADAPTER_H */
