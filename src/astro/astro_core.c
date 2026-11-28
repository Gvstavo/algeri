#include "astro_core.h"

#include <math.h>
#include <string.h>

#include "dignities.h"
#include "ephem_adapter.h"

/* Corpo do adaptador de cada planeta, na ordem do enum Planet. */
static const EphemBody planet_bodies[PLANET_COUNT] = {
    EPHEM_SUN, EPHEM_MOON, EPHEM_MERCURY, EPHEM_VENUS, EPHEM_MARS, EPHEM_JUPITER, EPHEM_SATURN,
};

const char *astro_core_version(void)
{
    return ALGEDI_VERSION;
}

double astro_normalize(double degrees)
{
    double r = fmod(degrees, 360.0);
    if (r < 0.0) {
        r += 360.0;
    }
    /* fmod de um valor negativo minúsculo pode dar exatamente 360. */
    return r >= 360.0 ? 0.0 : r;
}

int astro_sign_of(double longitude)
{
    if (!isfinite(longitude)) {
        return -1;
    }
    return (int)(astro_normalize(longitude) / 30.0);
}

double astro_julian_day(int year, int month, int day, double hour_ut)
{
    return ephem_julday(year, month, day, hour_ut);
}

AstroStatus astro_init(const char *ephe_path, char *err, size_t err_len)
{
    return ephem_init(ephe_path, err, err_len) ? ASTRO_OK : ASTRO_ERR_EPHEMERIS;
}

void astro_shutdown(void)
{
    ephem_shutdown();
}

static bool input_is_valid(const ChartInput *in, char *err, size_t err_len)
{
    if (!isfinite(in->jd_ut) || !isfinite(in->latitude) || !isfinite(in->longitude)) {
        ephem_set_error(err, err_len, "entrada com valor não numérico");
        return false;
    }
    if (in->latitude < -90.0 || in->latitude > 90.0) {
        ephem_set_error(err, err_len, "latitude fora de [-90, 90]");
        return false;
    }
    if (in->longitude < -180.0 || in->longitude > 180.0) {
        ephem_set_error(err, err_len, "longitude fora de [-180, 180]");
        return false;
    }
    if (in->jd_ut < ASTRO_JD_MIN || in->jd_ut >= ASTRO_JD_MAX) {
        ephem_set_error(err, err_len, "data fora do período coberto pelas efemérides (1800 a 2399)");
        return false;
    }
    if (in->node_type != NODE_TRUE && in->node_type != NODE_MEAN) {
        ephem_set_error(err, err_len, "tipo de nodo inválido");
        return false;
    }
    return true;
}

static BodyPosition body_from(const double xx[6])
{
    BodyPosition b = {
        .longitude = astro_normalize(xx[0]),
        .latitude = xx[1],
        .speed = xx[3],
        .retrograde = xx[3] < 0.0,
    };
    return b;
}

static AstroStatus compute_bodies(const ChartInput *in, ChartResult *out, char *err,
                                  size_t err_len)
{
    double xx[6];

    for (int p = 0; p < PLANET_COUNT; p++) {
        if (!ephem_calc_body(in->jd_ut, planet_bodies[p], xx, err, err_len)) {
            return ASTRO_ERR_EPHEMERIS;
        }
        out->planets[p] = body_from(xx);
    }

    EphemBody node = in->node_type == NODE_MEAN ? EPHEM_MEAN_NODE : EPHEM_TRUE_NODE;
    if (!ephem_calc_body(in->jd_ut, node, xx, err, err_len)) {
        return ASTRO_ERR_EPHEMERIS;
    }
    out->north_node = body_from(xx);
    out->south_node = out->north_node;
    out->south_node.longitude = astro_normalize(out->north_node.longitude + 180.0);
    out->south_node.latitude = -out->north_node.latitude;
    return ASTRO_OK;
}

/*
 * Placidus; onde ele não existe (dentro do círculo polar), Casas Iguais a
 * partir do Ascendente, com aviso. O critério é a própria falha do Placidus
 * na Swiss Ephemeris, e não um limiar fixo de latitude.
 */
static AstroStatus compute_houses(const ChartInput *in, ChartResult *out, char *err,
                                  size_t err_len)
{
    double cusps[13];
    double ascmc[10];

    out->house_system = HOUSES_PLACIDUS;
    if (!ephem_houses(in->jd_ut, in->latitude, in->longitude, 'P', cusps, ascmc, NULL, 0)) {
        out->house_system = HOUSES_EQUAL;
        out->warnings |= CHART_WARN_PLACIDUS_FALLBACK;
        if (!ephem_houses(in->jd_ut, in->latitude, in->longitude, 'E', cusps, ascmc, err,
                          err_len)) {
            return ASTRO_ERR_EPHEMERIS;
        }
    }

    for (int i = 0; i < 12; i++) {
        out->cusps[i] = astro_normalize(cusps[i + 1]);
    }
    out->asc = astro_normalize(ascmc[0]);
    out->mc = astro_normalize(ascmc[1]);
    return ASTRO_OK;
}

/*
 * Seita: diurna se o Sol está acima do horizonte. O arco eclíptico acima do
 * horizonte vai do Descendente ao Ascendente passando pelo MC, ou seja, o Sol
 * está acima quando (ASC − Sol) mod 360 ∈ (0, 180). A latitude eclíptica do
 * Sol é desprezível. Sol exatamente sobre o horizonte conta como noturno.
 */
static bool is_diurnal(double asc, double sun)
{
    double arc = astro_normalize(asc - sun);
    return arc > 0.0 && arc < 180.0;
}

AstroStatus astro_compute(const ChartInput *in, ChartResult *out, char *err, size_t err_len)
{
    if (in == NULL || out == NULL) {
        ephem_set_error(err, err_len, "argumento nulo");
        return ASTRO_ERR_INVALID_INPUT;
    }
    if (!input_is_valid(in, err, err_len)) {
        return ASTRO_ERR_INVALID_INPUT;
    }
    /* O mutex fica com esta thread durante todo o mapa. */
    if (!ephem_acquire()) {
        ephem_set_error(err, err_len, "astro_init() não foi chamada ou falhou");
        return ASTRO_ERR_NOT_INITIALIZED;
    }

    memset(out, 0, sizeof *out);
    AstroStatus status = compute_bodies(in, out, err, err_len);
    if (status == ASTRO_OK) {
        status = compute_houses(in, out, err, err_len);
    }
    ephem_release();

    if (status == ASTRO_OK) {
        out->diurnal = is_diurnal(out->asc, out->planets[PLANET_SUN].longitude);
        dignity_fill_chart(out);
    } else {
        memset(out, 0, sizeof *out); /* resultado parcial nunca vaza */
    }
    return status;
}
