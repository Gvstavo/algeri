/*
 * geo_repo: busca de cidades no geo.db (só leitura). Decisão 0005.
 * Uma conexão por thread (SQLite com SQLITE_THREADSAFE=2).
 */
#ifndef ALGEDI_GEO_REPO_H
#define ALGEDI_GEO_REPO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct sqlite3 sqlite3;

/* Versão do esquema do geo.db, gravada pelo import_geonames em meta. */
#define GEO_SCHEMA_VERSION "2"

#define GEO_MAX_QUERY_BYTES 100
#define GEO_MAX_TERMS 8
#define GEO_MIN_TERM_BYTES 2   /* termos menores são ignorados */
#define GEO_MAX_RESULTS 50
#define GEO_QUERY_DEADLINE_MS 200
/* Maior zona IANA aceita (a maior real tem 30 bytes). */
#define GEO_MAX_TIMEZONE_BYTES 64

typedef struct {
    int64_t id;            /* geonameid */
    char name[801];        /* até 200 caracteres UTF-8 */
    char admin1[801];      /* estado/província (vazio se desconhecido) */
    char country_code[3];
    char country[401];
    double latitude;
    double longitude;
    int64_t population;
    char timezone[GEO_MAX_TIMEZONE_BYTES + 1]; /* zona IANA */
} GeoCity;

typedef enum {
    GEO_OK = 0,
    GEO_ERR_INVALID_QUERY,
    GEO_ERR_TIMEOUT,
    GEO_ERR_DB,
} GeoStatus;

/*
 * Abre o geo.db só para leitura e confere a versão do esquema. Devolve NULL
 * se o arquivo não existir, não for um geo.db ou tiver outra versão
 * (regenere com o import_geonames).
 */
sqlite3 *geo_repo_open(const char *path);
void geo_repo_close(sqlite3 *db);

/*
 * Converte o texto do usuário numa consulta FTS5 segura: termos de letras,
 * dígitos e caracteres UTF-8 (pontuação Unicode comum separa termos), com pelo
 * menos GEO_MIN_TERM_BYTES bytes, sem repetição, até GEO_MAX_TERMS, cada um
 * como "termo"*, unidos por AND. Devolve false se não sobrar termo ou se o
 * texto passar de GEO_MAX_QUERY_BYTES.
 */
bool geo_build_fts_query(const char *text, char *out, size_t out_len);

/* Verdadeiro se o texto parece uma zona IANA: [A-Za-z0-9_+-/], sem "..",
   sem '/' no início ou no fim, com até GEO_MAX_TIMEZONE_BYTES bytes. */
bool geo_timezone_is_well_formed(const char *tz);

/*
 * Busca cidades por nome (prefixo, sem acentos). Primeiro as que casam no
 * nome principal, depois as que casam só em nomes alternativos; em cada grupo,
 * por população. out tem espaço para limit itens (1..GEO_MAX_RESULTS);
 * *count recebe o total. Consultas que passam de GEO_QUERY_DEADLINE_MS são
 * interrompidas (GEO_ERR_TIMEOUT).
 */
GeoStatus geo_search(sqlite3 *db, const char *text, int limit, GeoCity *out, int *count);

/* Data da importação (AAAA-MM-DD) gravada pelo import_geonames; "" se não há. */
void geo_repo_import_date(sqlite3 *db, char *out, size_t out_len);

#endif /* ALGEDI_GEO_REPO_H */
