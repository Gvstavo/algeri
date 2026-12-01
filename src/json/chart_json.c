#include "chart_json.h"

#include <math.h>
#include <string.h>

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

const char *chart_part_id(int part)
{
    return part >= 0 && part < PART_COUNT ? part_ids[part] : NULL;
}

const char *chart_planet_id(int planet)
{
    return planet >= 0 && planet < PLANET_COUNT ? planet_ids[planet] : NULL;
}

int chart_part_from_id(const char *id, size_t len)
{
    for (int i = 0; i < PART_COUNT; i++) {
        if (strlen(part_ids[i]) == len && strncmp(id, part_ids[i], len) == 0) {
            return i;
        }
    }
    return -1;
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

cJSON *chart_json(const ChartInput *in, const ChartResult *r)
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
        cJSON_AddNumberToObject(body, "house", r->houses[p]);
        cJSON_AddBoolToObject(body, "joy", r->joys[p]);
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

