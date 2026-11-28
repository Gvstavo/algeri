/*
 * astro_cli: calcula um mapa com o astro_core e imprime o resultado em JSON.
 * Ferramenta de desenvolvimento para testar o núcleo.
 *
 * Uso:
 *   astro_cli (--jd JD | --utc AAAA-MM-DDTHH:MM[:SS]) --lat LAT --lon LON
 *             [--mean-node] [--parts LISTA] [--ephe PASTA]
 */
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "astro_core.h"
#include "cJSON.h"

static const char *const planet_ids[PLANET_COUNT] = {
    "sun", "moon", "mercury", "venus", "mars", "jupiter", "saturn",
};

static const char *const part_ids[PART_COUNT] = {
    "fortune", "spirit", "eros", "necessity", "courage", "victory", "nemesis",
};

static const char *const aspect_ids[ASPECT_TYPE_COUNT] = {
    "conjunction", "sextile", "square", "trine", "opposition",
};

/* Ids dos pontos que não são planetas, a partir de CHART_POINT_ASC. */
static const char *const point_ids[CHART_POINT_COUNT - PLANET_COUNT] = {
    "asc", "mc", "dsc", "ic", "north_node", "south_node", "fortune",
};

static const char *const sign_ids[12] = {
    "aries", "taurus", "gemini", "cancer", "leo", "virgo",
    "libra", "scorpio", "sagittarius", "capricorn", "aquarius", "pisces",
};

typedef struct {
    ChartInput input;
    const char *ephe_path;
    bool has_time;
    bool has_lat;
    bool has_lon;
} CliOptions;

static void usage(FILE *out)
{
    fprintf(out,
            "astro_cli %s\n"
            "Uso: astro_cli (--jd JD | --utc AAAA-MM-DDTHH:MM[:SS]) --lat LAT --lon LON\n"
            "               [--mean-node] [--parts LISTA] [--ephe PASTA]\n"
            "  --jd         dia juliano em UT\n"
            "  --utc        data e hora em UT (calendário gregoriano)\n"
            "  --lat/--lon  graus decimais (norte e leste positivos)\n"
            "  --mean-node  nodo médio (padrão: verdadeiro)\n"
            "  --parts      partes opcionais separadas por vírgula, ou all\n"
            "               (eros,necessity,courage,victory,nemesis)\n"
            "  --ephe       pasta das efemérides, caminho absoluto (padrão: %s)\n",
            ALGEDI_VERSION, ALGEDI_DEFAULT_EPHE_DIR);
}

static bool parse_double(const char *text, double *value)
{
    char *end = NULL;
    errno = 0;
    double v = strtod(text, &end);
    if (errno != 0 || end == text || *end != '\0' || !isfinite(v)) {
        return false;
    }
    *value = v;
    return true;
}

/* Lê exatamente `digits` dígitos decimais a partir de *p. */
static bool read_fixed_int(const char **p, int digits, int *value)
{
    int v = 0;
    for (int i = 0; i < digits; i++) {
        char c = (*p)[i];
        if (c < '0' || c > '9') {
            return false;
        }
        v = v * 10 + (c - '0');
    }
    *p += digits;
    *value = v;
    return true;
}

static bool expect_char(const char **p, char c)
{
    if (**p != c) {
        return false;
    }
    (*p)++;
    return true;
}

static int days_in_month(int year, int month)
{
    static const int days[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    return (month == 2 && leap) ? 29 : days[month - 1];
}

/* Aceita exatamente AAAA-MM-DDTHH:MM ou AAAA-MM-DDTHH:MM:SS (UT, gregoriano). */
static bool parse_utc(const char *text, double *jd)
{
    const char *p = text;
    int year, month, day, hour, minute, second = 0;

    if (!read_fixed_int(&p, 4, &year) || !expect_char(&p, '-') ||
        !read_fixed_int(&p, 2, &month) || !expect_char(&p, '-') ||
        !read_fixed_int(&p, 2, &day) || !expect_char(&p, 'T') ||
        !read_fixed_int(&p, 2, &hour) || !expect_char(&p, ':') ||
        !read_fixed_int(&p, 2, &minute)) {
        return false;
    }
    if (*p == ':') {
        p++;
        if (!read_fixed_int(&p, 2, &second)) {
            return false;
        }
    }
    if (*p != '\0') {
        return false;
    }
    if (month < 1 || month > 12 || day < 1 || day > days_in_month(year, month) ||
        hour > 23 || minute > 59 || second > 59) {
        return false;
    }
    *jd = astro_julian_day(year, month, day, hour + minute / 60.0 + second / 3600.0);
    return true;
}

/* Lista de partes opcionais separadas por vírgula, ou "all". */
static bool parse_parts(const char *text, unsigned *mask)
{
    if (strcmp(text, "all") == 0) {
        *mask = PARTS_OPTIONAL;
        return true;
    }
    unsigned result = 0;
    const char *p = text;
    while (*p != '\0') {
        size_t len = strcspn(p, ",");
        bool found = false;
        for (int i = 0; i < PART_COUNT; i++) {
            if ((PARTS_OPTIONAL & PART_BIT(i)) && strlen(part_ids[i]) == len &&
                strncmp(p, part_ids[i], len) == 0) {
                result |= PART_BIT(i);
                found = true;
            }
        }
        if (!found) {
            return false;
        }
        p += len;
        if (*p == ',') {
            p++;
        }
    }
    *mask = result;
    return true;
}

static bool parse_args(int argc, char **argv, CliOptions *opt)
{
    for (int i = 1; i < argc; i++) {
        const char *arg = argv[i];
        const char *val = (i + 1 < argc) ? argv[i + 1] : NULL;

        if (strcmp(arg, "--mean-node") == 0) {
            opt->input.node_type = NODE_MEAN;
            continue;
        }
        if (strcmp(arg, "--help") == 0 || strcmp(arg, "-h") == 0) {
            usage(stdout);
            exit(EXIT_SUCCESS);
        }
        if (val == NULL) {
            fprintf(stderr, "opção sem valor ou desconhecida: %s\n", arg);
            return false;
        }
        bool ok;
        if (strcmp(arg, "--jd") == 0) {
            ok = parse_double(val, &opt->input.jd_ut);
            opt->has_time = true;
        } else if (strcmp(arg, "--utc") == 0) {
            ok = parse_utc(val, &opt->input.jd_ut);
            opt->has_time = true;
        } else if (strcmp(arg, "--lat") == 0) {
            ok = parse_double(val, &opt->input.latitude);
            opt->has_lat = true;
        } else if (strcmp(arg, "--lon") == 0) {
            ok = parse_double(val, &opt->input.longitude);
            opt->has_lon = true;
        } else if (strcmp(arg, "--parts") == 0) {
            ok = parse_parts(val, &opt->input.optional_parts);
        } else if (strcmp(arg, "--ephe") == 0) {
            opt->ephe_path = val;
            ok = true;
        } else {
            fprintf(stderr, "opção desconhecida: %s\n", arg);
            return false;
        }
        if (!ok) {
            fprintf(stderr, "valor inválido para %s: %s\n", arg, val);
            return false;
        }
        i++;
    }
    if (!opt->has_time || !opt->has_lat || !opt->has_lon) {
        fprintf(stderr, "informe --jd ou --utc, --lat e --lon\n");
        return false;
    }
    return true;
}

static const char *planet_id(Planet p)
{
    return planet_is_valid(p) ? planet_ids[p] : NULL;
}

/* Adiciona o id do planeta, ou null quando não há senhor. */
static void add_planet(cJSON *obj, const char *key, Planet p)
{
    const char *id = planet_id(p);
    if (id) {
        cJSON_AddStringToObject(obj, key, id);
    } else {
        cJSON_AddNullToObject(obj, key);
    }
}

static cJSON *rulers_json(const PointRulers *r)
{
    cJSON *obj = cJSON_CreateObject();
    add_planet(obj, "domicile", r->domicile);
    add_planet(obj, "exaltation", r->exaltation);
    add_planet(obj, "triplicity", r->triplicity);
    add_planet(obj, "term", r->term);
    add_planet(obj, "face", r->face);
    add_planet(obj, "decan", r->decan);
    return obj;
}

static cJSON *dignity_json(const EssentialDignity *d)
{
    cJSON *obj = cJSON_CreateObject();
    cJSON_AddBoolToObject(obj, "domicile", d->domicile);
    cJSON_AddBoolToObject(obj, "exaltation", d->exaltation);
    cJSON_AddBoolToObject(obj, "triplicity", d->triplicity);
    cJSON_AddBoolToObject(obj, "term", d->term);
    cJSON_AddBoolToObject(obj, "face", d->face);
    cJSON_AddBoolToObject(obj, "detriment", d->detriment);
    cJSON_AddBoolToObject(obj, "fall", d->fall);
    cJSON_AddBoolToObject(obj, "peregrine", d->peregrine);
    cJSON_AddNumberToObject(obj, "score", d->score);
    return obj;
}

static cJSON *almuten_json(const Almuten *a)
{
    cJSON *obj = cJSON_CreateObject();
    cJSON *list = cJSON_AddArrayToObject(obj, "planets");
    for (int i = 0; i < a->count; i++) {
        const char *id = planet_id(a->planets[i]);
        if (id) {
            cJSON_AddItemToArray(list, cJSON_CreateString(id));
        }
    }
    cJSON_AddNumberToObject(obj, "score", a->score);
    return obj;
}

/* Id do signo de uma longitude (o núcleo só devolve longitudes finitas). */
static const char *sign_id(double longitude)
{
    int sign = astro_sign_of(longitude);
    return sign >= 0 ? sign_ids[sign] : "unknown";
}

static cJSON *body_json(const BodyPosition *b, const char *id)
{
    cJSON *obj = cJSON_CreateObject();
    if (id) {
        cJSON_AddStringToObject(obj, "id", id);
    }
    int sign = astro_sign_of(b->longitude);
    if (sign < 0) {
        sign = 0; /* inalcançável: o núcleo só devolve longitudes finitas */
    }
    cJSON_AddNumberToObject(obj, "longitude", b->longitude);
    cJSON_AddNumberToObject(obj, "latitude", b->latitude);
    cJSON_AddNumberToObject(obj, "speed", b->speed);
    cJSON_AddBoolToObject(obj, "retrograde", b->retrograde);
    cJSON_AddStringToObject(obj, "sign", sign_ids[sign]);
    cJSON_AddNumberToObject(obj, "degree_in_sign", b->longitude - 30.0 * sign);
    return obj;
}

static cJSON *chart_json(const ChartInput *in, const ChartResult *r)
{
    cJSON *root = cJSON_CreateObject();

    cJSON *input = cJSON_AddObjectToObject(root, "input");
    cJSON_AddNumberToObject(input, "jd_ut", in->jd_ut);
    cJSON_AddNumberToObject(input, "latitude", in->latitude);
    cJSON_AddNumberToObject(input, "longitude", in->longitude);
    cJSON_AddStringToObject(input, "node_type", in->node_type == NODE_MEAN ? "mean" : "true");

    cJSON_AddStringToObject(root, "house_system",
                            r->house_system == HOUSES_PLACIDUS ? "placidus" : "equal");
    cJSON_AddStringToObject(root, "sect", r->diurnal ? "diurnal" : "nocturnal");

    cJSON *warnings = cJSON_AddArrayToObject(root, "warnings");
    if (r->warnings & CHART_WARN_PLACIDUS_FALLBACK) {
        cJSON_AddItemToArray(warnings, cJSON_CreateString("placidus_fallback_equal"));
    }


    cJSON *angles = cJSON_AddObjectToObject(root, "angles");
    cJSON_AddNumberToObject(angles, "asc", r->asc);
    cJSON_AddNumberToObject(angles, "mc", r->mc);

    cJSON_AddItemToObject(root, "cusps", cJSON_CreateDoubleArray(r->cusps, 12));

    cJSON_AddItemToObject(angles, "asc_rulers", rulers_json(&r->asc_rulers));
    cJSON_AddItemToObject(angles, "mc_rulers", rulers_json(&r->mc_rulers));

    cJSON *planets = cJSON_AddArrayToObject(root, "planets");
    for (int p = 0; p < PLANET_COUNT; p++) {
        cJSON *body = body_json(&r->planets[p], planet_ids[p]);
        cJSON_AddItemToObject(body, "rulers", rulers_json(&r->planet_rulers[p]));
        cJSON_AddItemToObject(body, "dignity", dignity_json(&r->dignities[p]));
        cJSON_AddItemToArray(planets, body);
    }

    cJSON *almuten = cJSON_AddObjectToObject(root, "almuten");
    cJSON_AddItemToObject(almuten, "asc", almuten_json(&r->almuten_asc));
    cJSON_AddItemToObject(almuten, "mc", almuten_json(&r->almuten_mc));
    cJSON_AddItemToObject(almuten, "fortune", almuten_json(&r->almuten_fortune));

    cJSON *aspects = cJSON_AddArrayToObject(root, "aspects");
    for (int i = 0; i < r->aspect_count; i++) {
        const Aspect *a = &r->aspects[i];
        cJSON *obj = cJSON_CreateObject();
        add_planet(obj, "first", a->first);
        add_planet(obj, "second", a->second);
        cJSON_AddStringToObject(obj, "type", aspect_ids[a->type]);
        cJSON_AddNumberToObject(obj, "orb", a->orb);
        cJSON_AddBoolToObject(obj, "applying", a->applying);
        cJSON_AddItemToArray(aspects, obj);
    }

    cJSON *parts = cJSON_AddArrayToObject(root, "parts");
    for (int p = 0; p < PART_COUNT; p++) {
        if (r->parts_present & PART_BIT(p)) {
            cJSON *obj = cJSON_CreateObject();
            cJSON_AddStringToObject(obj, "id", part_ids[p]);
            cJSON_AddNumberToObject(obj, "longitude", r->parts[p]);
            cJSON_AddStringToObject(obj, "sign", sign_id(r->parts[p]));
            if (p == PART_FORTUNE) {
                cJSON_AddItemToObject(obj, "rulers", rulers_json(&r->fortune_rulers));
            }
            cJSON_AddItemToArray(parts, obj);
        }
    }

    cJSON *stars = cJSON_AddArrayToObject(root, "fixed_stars");
    for (int s = 0; s < ASTRO_STAR_COUNT; s++) {
        cJSON *obj = cJSON_CreateObject();
        cJSON_AddStringToObject(obj, "name", astro_star_name(s));
        cJSON_AddNumberToObject(obj, "longitude", r->stars[s].longitude);
        cJSON_AddNumberToObject(obj, "latitude", r->stars[s].latitude);
        cJSON_AddNumberToObject(obj, "magnitude", r->stars[s].magnitude);
        cJSON_AddBoolToObject(obj, "behenian", astro_star_is_behenian(s));
        cJSON_AddBoolToObject(obj, "royal", astro_star_is_royal(s));
        cJSON_AddItemToArray(stars, obj);
    }

    cJSON *conj = cJSON_AddArrayToObject(root, "star_conjunctions");
    for (int i = 0; i < r->star_conjunction_count; i++) {
        const StarConjunction *c = &r->star_conjunctions[i];
        cJSON *obj = cJSON_CreateObject();
        cJSON_AddStringToObject(obj, "star", astro_star_name(c->star));
        cJSON_AddStringToObject(obj, "point", c->point < PLANET_COUNT
                                                  ? planet_ids[c->point]
                                                  : point_ids[c->point - PLANET_COUNT]);
        cJSON_AddNumberToObject(obj, "orb", c->orb);
        cJSON_AddItemToArray(conj, obj);
    }

    cJSON *nodes = cJSON_AddObjectToObject(root, "nodes");
    cJSON_AddItemToObject(nodes, "north", body_json(&r->north_node, NULL));
    cJSON_AddItemToObject(nodes, "south", body_json(&r->south_node, NULL));
    return root;
}

int main(int argc, char **argv)
{
    CliOptions opt = {
        .input = {.node_type = NODE_TRUE},
        .ephe_path = ALGEDI_DEFAULT_EPHE_DIR,
    };
    if (!parse_args(argc, argv, &opt)) {
        usage(stderr);
        return EXIT_FAILURE;
    }

    char err[ASTRO_ERR_LEN] = "";
    if (astro_init(opt.ephe_path, err, sizeof err) != ASTRO_OK) {
        fprintf(stderr, "erro ao inicializar as efemérides em %s: %s\n", opt.ephe_path, err);
        return EXIT_FAILURE;
    }

    ChartResult result;
    AstroStatus status = astro_compute(&opt.input, &result, err, sizeof err);
    if (status != ASTRO_OK) {
        fprintf(stderr, "erro: %s\n", err);
        astro_shutdown();
        return EXIT_FAILURE;
    }

    cJSON *json = chart_json(&opt.input, &result);
    char *text = json ? cJSON_Print(json) : NULL;
    int rc = EXIT_FAILURE;
    if (text) {
        puts(text);
        rc = EXIT_SUCCESS;
    } else {
        fprintf(stderr, "erro: sem memória para gerar o JSON\n");
    }
    cJSON_free(text);
    cJSON_Delete(json);
    astro_shutdown();
    return rc;
}
