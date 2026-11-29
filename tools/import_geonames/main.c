/*
 * import_geonames: gera o geo.db a partir dos arquivos do GeoNames.
 *
 * Uso:
 *   unzip -p downloads/geonames/cities1000.zip | \
 *     import_geonames --cities - \
 *                     --admin1 downloads/geonames/admin1CodesASCII.txt \
 *                     --countries downloads/geonames/countryInfo.txt \
 *                     --out data/geo.db
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "geonames_import.h"

static void usage(FILE *out)
{
    fprintf(out,
            "import_geonames %s\n"
            "Uso: import_geonames --cities ARQ|- --admin1 ARQ --countries ARQ --out BANCO\n"
            "  --cities     cities1000.txt (ou - para ler da entrada padrão)\n"
            "  --admin1     admin1CodesASCII.txt\n"
            "  --countries  countryInfo.txt\n"
            "  --out        banco a gerar (substituído de forma atômica)\n",
            ALGEDI_VERSION);
}

static FILE *open_input(const char *path)
{
    return strcmp(path, "-") == 0 ? stdin : fopen(path, "r");
}

int main(int argc, char **argv)
{
    const char *cities_path = NULL, *admin1_path = NULL, *countries_path = NULL;
    const char *out_path = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            usage(stdout);
            return EXIT_SUCCESS;
        }
        if (i + 1 >= argc) {
            fprintf(stderr, "opção sem valor ou desconhecida: %s\n", argv[i]);
            usage(stderr);
            return EXIT_FAILURE;
        }
        const char *val = argv[++i];
        if (strcmp(argv[i - 1], "--cities") == 0) {
            cities_path = val;
        } else if (strcmp(argv[i - 1], "--admin1") == 0) {
            admin1_path = val;
        } else if (strcmp(argv[i - 1], "--countries") == 0) {
            countries_path = val;
        } else if (strcmp(argv[i - 1], "--out") == 0) {
            out_path = val;
        } else {
            fprintf(stderr, "opção desconhecida: %s\n", argv[i - 1]);
            usage(stderr);
            return EXIT_FAILURE;
        }
    }
    if (!cities_path || !admin1_path || !countries_path || !out_path) {
        usage(stderr);
        return EXIT_FAILURE;
    }
    if (strcmp(admin1_path, "-") == 0 || strcmp(countries_path, "-") == 0) {
        fprintf(stderr, "só --cities pode ler da entrada padrão\n");
        return EXIT_FAILURE;
    }

    FILE *cities = open_input(cities_path);
    FILE *admin1 = fopen(admin1_path, "r");
    FILE *countries = fopen(countries_path, "r");
    int rc = EXIT_FAILURE;

    if (!cities || !admin1 || !countries) {
        fprintf(stderr, "não foi possível abrir: %s\n",
                !cities ? cities_path : !admin1 ? admin1_path : countries_path);
    } else {
        GeonamesStats stats;
        char err[512] = "";
        if (geonames_import(cities, admin1, countries, out_path, &stats, err, sizeof err)) {
            printf("geo.db gerado em %s: %ld países, %ld regiões, %ld cidades (%ld linhas "
                   "descartadas)\n",
                   out_path, stats.countries, stats.admin1, stats.cities, stats.skipped);
            rc = EXIT_SUCCESS;
        } else {
            fprintf(stderr, "erro: %s\n", err);
        }
    }
    if (cities && cities != stdin) {
        fclose(cities);
    }
    if (admin1) {
        fclose(admin1);
    }
    if (countries) {
        fclose(countries);
    }
    return rc;
}
