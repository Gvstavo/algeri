/*
 * Testes do import_geonames e da busca de cidades (fatia 3a). Decisão 0005.
 */
#include <stdio.h>
#include <string.h>

#include "geo_repo.h"
#include "geonames_import.h"
#include "sqlite3.h"
#include "unity.h"

#define FIXTURE(name) ALGEDI_TEST_FIXTURES "/geonames/" name
#define OUT_DB ALGEDI_TEST_TMP "/test_geo.db"

static sqlite3 *db;
static GeonamesStats stats;

static bool import_fixtures(const char *cities_file, char *err, size_t err_len)
{
    FILE *cities = fopen(cities_file, "r");
    FILE *admin1 = fopen(FIXTURE("admin1.txt"), "r");
    FILE *countries = fopen(FIXTURE("countries.txt"), "r");
    TEST_ASSERT_NOT_NULL(cities);
    TEST_ASSERT_NOT_NULL(admin1);
    TEST_ASSERT_NOT_NULL(countries);
    bool ok = geonames_import(cities, admin1, countries, OUT_DB, &stats, err, err_len);
    fclose(cities);
    fclose(admin1);
    fclose(countries);
    return ok;
}

void setUp(void)
{
    char err[512] = "";
    remove(OUT_DB);
    TEST_ASSERT_TRUE_MESSAGE(import_fixtures(FIXTURE("cities.txt"), err, sizeof err), err);
    db = geo_repo_open(OUT_DB);
    TEST_ASSERT_NOT_NULL(db);
}

void tearDown(void)
{
    geo_repo_close(db);
    db = NULL;
    remove(OUT_DB);
}

/* --- Importação ---------------------------------------------------------- */

static void test_import_counts_and_skips(void)
{
    TEST_ASSERT_EQUAL_INT(2, stats.countries);
    TEST_ASSERT_EQUAL_INT(4, stats.admin1);
    TEST_ASSERT_EQUAL_INT(4, stats.cities);
    /* coordenada não numérica, colunas a menos, sem zona, latitude 91,
       geonameid duplicado, zona malformada ("../../etc/passwd"). */
    TEST_ASSERT_EQUAL_INT(6, stats.skipped);

    /* Nenhuma sobra do arquivo temporário. */
    FILE *tmp = fopen(OUT_DB ".tmp", "r");
    TEST_ASSERT_NULL(tmp);
}

static void test_import_without_cities_fails_and_keeps_old_db(void)
{
    char err[512] = "";
    geo_repo_close(db);
    db = NULL;
    /* admin1.txt não tem 19 colunas: nenhuma cidade válida. */
    TEST_ASSERT_FALSE(import_fixtures(FIXTURE("admin1.txt"), err, sizeof err));
    TEST_ASSERT_TRUE(err[0] != '\0');

    /* O banco anterior continua lá, íntegro. */
    db = geo_repo_open(OUT_DB);
    TEST_ASSERT_NOT_NULL(db);
    GeoCity out[5];
    int n = 0;
    TEST_ASSERT_EQUAL(GEO_OK, geo_search(db, "london", 5, out, &n));
    TEST_ASSERT_EQUAL_INT(1, n);
}

/* --- Consulta FTS -------------------------------------------------------- */

static void test_fts_query_builder(void)
{
    char q[256];
    TEST_ASSERT_TRUE(geo_build_fts_query("sao paulo", q, sizeof q));
    TEST_ASSERT_EQUAL_STRING("\"sao\"* AND \"paulo\"*", q);

    /* Sintaxe FTS e aspas do usuário viram separadores, nunca operadores;
       termos de 1 byte ("x") são ignorados. */
    TEST_ASSERT_TRUE(geo_build_fts_query("lon\" OR name:* NEAR(x", q, sizeof q));
    TEST_ASSERT_EQUAL_STRING("\"lon\"* AND \"OR\"* AND \"name\"* AND \"NEAR\"*", q);

    /* Termos repetidos entram uma vez só. */
    TEST_ASSERT_TRUE(geo_build_fts_query("aa aa aa bb", q, sizeof q));
    TEST_ASSERT_EQUAL_STRING("\"aa\"* AND \"bb\"*", q);

    /* Só termos curtos: nada a buscar. */
    TEST_ASSERT_FALSE(geo_build_fts_query("a b c d e f g h", q, sizeof q));

    /* Pontuação Unicode e emoji separam termos (travessão, aspas, «», NBSP). */
    TEST_ASSERT_TRUE(geo_build_fts_query("São Paulo – \u201crio\u201d «x» \u00a0 bb\U0001F600cc", q,
                                         sizeof q));
    TEST_ASSERT_EQUAL_STRING("\"São\"* AND \"Paulo\"* AND \"rio\"* AND \"bb\"* AND \"cc\"*", q);
    TEST_ASSERT_FALSE(geo_build_fts_query("« — »", q, sizeof q));

    /* Bytes UTF-8 ficam dentro do termo. */
    TEST_ASSERT_TRUE(geo_build_fts_query("São", q, sizeof q));
    TEST_ASSERT_EQUAL_STRING("\"São\"*", q);

    /* Vazio, só pontuação, longo demais: recusados. */
    TEST_ASSERT_FALSE(geo_build_fts_query("", q, sizeof q));
    TEST_ASSERT_FALSE(geo_build_fts_query(" ,.-*\"", q, sizeof q));
    char longq[GEO_MAX_QUERY_BYTES + 2];
    memset(longq, 'a', sizeof longq - 1);
    longq[sizeof longq - 1] = '\0';
    TEST_ASSERT_FALSE(geo_build_fts_query(longq, q, sizeof q));

    /* No máximo GEO_MAX_TERMS termos. */
    TEST_ASSERT_TRUE(geo_build_fts_query("aa bb cc dd ee ff gg hh ii jj", q, sizeof q));
    TEST_ASSERT_EQUAL_STRING("\"aa\"* AND \"bb\"* AND \"cc\"* AND \"dd\"* AND \"ee\"* AND "
                             "\"ff\"* AND \"gg\"* AND \"hh\"*",
                             q);

    /* Buffer de saída pequeno: recusa em vez de truncar. */
    char tiny[8];
    TEST_ASSERT_FALSE(geo_build_fts_query("sao paulo", tiny, sizeof tiny));
}

/* --- Busca --------------------------------------------------------------- */

static void test_search_without_accents_and_by_prefix(void)
{
    GeoCity out[10];
    int n = 0;
    TEST_ASSERT_EQUAL(GEO_OK, geo_search(db, "sao pau", 10, out, &n));
    TEST_ASSERT_EQUAL_INT(3, n);
    /* Ordenado por população: a capital primeiro. */
    TEST_ASSERT_EQUAL_STRING("São Paulo", out[0].name);
    TEST_ASSERT_EQUAL_STRING("São Paulo", out[0].admin1);
    TEST_ASSERT_EQUAL_STRING("BR", out[0].country_code);
    TEST_ASSERT_EQUAL_STRING("Brazil", out[0].country);
    TEST_ASSERT_EQUAL_STRING("America/Sao_Paulo", out[0].timezone);
    TEST_ASSERT_DOUBLE_WITHIN(1e-9, -23.5475, out[0].latitude);
    TEST_ASSERT_EQUAL_STRING("São Paulo de Olivença", out[1].name);
    TEST_ASSERT_EQUAL_STRING("Amazonas", out[1].admin1);

    /* Travessão colado não zera o resultado. */
    TEST_ASSERT_EQUAL(GEO_OK, geo_search(db, "São Paulo –", 10, out, &n));
    TEST_ASSERT_EQUAL_INT(3, n);

    /* Com acento também encontra. Londres (mais populosa) casa só por um nome
       alternativo e por isso fica depois das que casam no nome principal. */
    TEST_ASSERT_EQUAL(GEO_OK, geo_search(db, "São Paulo", 10, out, &n));
    TEST_ASSERT_EQUAL_INT(3, n);
    TEST_ASSERT_EQUAL_STRING("São Paulo", out[0].name);
    TEST_ASSERT_EQUAL_STRING("São Paulo de Olivença", out[1].name);
    TEST_ASSERT_EQUAL_STRING("London", out[2].name);
}

static void test_search_alternate_names_and_limit(void)
{
    GeoCity out[10];
    int n = 0;
    TEST_ASSERT_EQUAL(GEO_OK, geo_search(db, "Londres", 10, out, &n));
    TEST_ASSERT_EQUAL_INT(1, n);
    TEST_ASSERT_EQUAL_STRING("London", out[0].name);
    TEST_ASSERT_EQUAL_STRING("England", out[0].admin1);

    /* Correção conhecida: o GeoNames traz America/Recife para o distrito. */
    TEST_ASSERT_EQUAL(GEO_OK, geo_search(db, "noronha", 10, out, &n));
    TEST_ASSERT_EQUAL_INT(1, n);
    TEST_ASSERT_EQUAL_STRING("America/Noronha", out[0].timezone);

    TEST_ASSERT_EQUAL(GEO_OK, geo_search(db, "sao", 1, out, &n));
    TEST_ASSERT_EQUAL_INT(1, n);
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_QUERY, geo_search(db, "s", 1, out, &n));

    TEST_ASSERT_EQUAL(GEO_OK, geo_search(db, "inexistente", 10, out, &n));
    TEST_ASSERT_EQUAL_INT(0, n);
}

static void test_search_invalid_arguments(void)
{
    GeoCity out[1];
    int n = -1;
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_QUERY, geo_search(db, "", 1, out, &n));
    TEST_ASSERT_EQUAL_INT(0, n);
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_QUERY, geo_search(db, "sao", 0, out, &n));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_QUERY, geo_search(db, "sao", GEO_MAX_RESULTS + 1, out, &n));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_QUERY, geo_search(NULL, "sao", 1, out, &n));
    TEST_ASSERT_NULL(geo_repo_open(ALGEDI_TEST_TMP "/nao-existe.db"));
}

static void test_timezone_well_formed(void)
{
    TEST_ASSERT_TRUE(geo_timezone_is_well_formed("America/Sao_Paulo"));
    TEST_ASSERT_TRUE(geo_timezone_is_well_formed("Etc/GMT+3"));
    TEST_ASSERT_TRUE(geo_timezone_is_well_formed("America/Argentina/Buenos_Aires"));
    TEST_ASSERT_FALSE(geo_timezone_is_well_formed(""));
    TEST_ASSERT_FALSE(geo_timezone_is_well_formed("../../etc/passwd"));
    TEST_ASSERT_FALSE(geo_timezone_is_well_formed("/etc/localtime"));
    TEST_ASSERT_FALSE(geo_timezone_is_well_formed("America/"));
    TEST_ASSERT_FALSE(geo_timezone_is_well_formed("America/São_Paulo"));
    TEST_ASSERT_FALSE(geo_timezone_is_well_formed("America Sao"));
}

static void test_open_rejects_other_schema(void)
{
    const char *path = ALGEDI_TEST_TMP "/test_geo_old.db";
    sqlite3 *w = NULL;
    remove(path);
    TEST_ASSERT_EQUAL_INT(SQLITE_OK, sqlite3_open(path, &w));
    TEST_ASSERT_EQUAL_INT(SQLITE_OK,
                          sqlite3_exec(w,
                                       "CREATE TABLE meta (key TEXT PRIMARY KEY, value TEXT);"
                                       "INSERT INTO meta VALUES ('schema_version', '1');",
                                       NULL, NULL, NULL));
    sqlite3_close(w);
    TEST_ASSERT_NULL(geo_repo_open(path));
    remove(path);

    /* Arquivo que nem é banco SQLite. */
    TEST_ASSERT_NULL(geo_repo_open(FIXTURE("countries.txt")));
}

static void test_long_line_is_skipped_without_buffering(void)
{
    /* Uma linha de 200 KiB entre duas cidades válidas: é descartada e a
       leitura continua na linha seguinte. */
    FILE *cities = tmpfile();
    TEST_ASSERT_NOT_NULL(cities);
    fputs("1\tAntes\tAntes\t\t1.0\t1.0\tP\tPPL\tBR\t\t27\t\t\t\t5\t\t\tAmerica/Sao_Paulo\tx\n",
          cities);
    for (int i = 0; i < 200 * 1024; i++) {
        fputc('z', cities);
    }
    fputc('\n', cities);
    fputs("2\tDepois\tDepois\t\t2.0\t2.0\tP\tPPL\tBR\t\t27\t\t\t\t5\t\t\tAmerica/Sao_Paulo\tx\n",
          cities);
    rewind(cities);
    FILE *admin1 = fopen(FIXTURE("admin1.txt"), "r");
    FILE *countries = fopen(FIXTURE("countries.txt"), "r");
    GeonamesStats st;
    char err[512] = "";
    const char *path = ALGEDI_TEST_TMP "/test_geo_long.db";
    bool ok = geonames_import(cities, admin1, countries, path, &st, err, sizeof err);
    fclose(cities);
    fclose(admin1);
    fclose(countries);
    remove(path);
    TEST_ASSERT_TRUE_MESSAGE(ok, err);
    TEST_ASSERT_EQUAL_INT(2, st.cities);
    TEST_ASSERT_EQUAL_INT(1, st.skipped);
}

static void test_database_is_read_only(void)
{
    char *msg = NULL;
    int rc = sqlite3_exec(db, "DELETE FROM cities", NULL, NULL, &msg);
    sqlite3_free(msg);
    TEST_ASSERT_EQUAL_INT(SQLITE_READONLY, rc);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_import_counts_and_skips);
    RUN_TEST(test_import_without_cities_fails_and_keeps_old_db);
    RUN_TEST(test_fts_query_builder);
    RUN_TEST(test_search_without_accents_and_by_prefix);
    RUN_TEST(test_search_alternate_names_and_limit);
    RUN_TEST(test_search_invalid_arguments);
    RUN_TEST(test_timezone_well_formed);
    RUN_TEST(test_open_rejects_other_schema);
    RUN_TEST(test_long_line_is_skipped_without_buffering);
    RUN_TEST(test_database_is_read_only);
    return UNITY_END();
}
