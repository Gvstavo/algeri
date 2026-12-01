#include "dignities.h"

#include <math.h>

#include "tables/dignity_tables.h"

/* Pesos de Lilly. */
enum {
    SCORE_DOMICILE = 5,
    SCORE_EXALTATION = 4,
    SCORE_TRIPLICITY = 3,
    SCORE_TERM = 2,
    SCORE_FACE = 1,
    SCORE_DETRIMENT = -5,
    SCORE_FALL = -4,
    SCORE_PEREGRINE = -5,
};

static const PointRulers no_rulers = {
    PLANET_NONE, PLANET_NONE, PLANET_NONE, PLANET_NONE, PLANET_NONE, PLANET_NONE,
};

PointRulers dignity_rulers_at(double longitude, bool diurnal)
{
    int sign;
    double degree;
    if (!table_split(longitude, &sign, &degree)) {
        return no_rulers;
    }
    PointRulers r = {
        .domicile = table_domicile_ruler(sign),
        .exaltation = table_exaltation_ruler(sign),
        .triplicity = table_triplicity_ruler(sign, diurnal),
        .term = table_term_ruler(longitude),
        .face = table_face_ruler(longitude),
        .decan = table_decan_ruler(longitude),
    };
    return r;
}

/* O planeta é senhor de domicílio do signo oposto (exílio)? */
static bool in_detriment(Planet p, int sign)
{
    return table_domicile_ruler(sign + 6) == p;
}

EssentialDignity dignity_of(Planet p, double longitude, bool diurnal)
{
    EssentialDignity none = {0};
    int sign;
    double degree;
    if (!planet_is_valid(p) || !table_split(longitude, &sign, &degree)) {
        return none;
    }
    PointRulers r = dignity_rulers_at(longitude, diurnal);
    EssentialDignity d = {
        .domicile = r.domicile == p,
        .exaltation = r.exaltation == p,
        .triplicity = r.triplicity == p,
        .term = r.term == p,
        .face = r.face == p,
        .detriment = in_detriment(p, sign),
        .fall = table_exaltation_sign(p) == (sign + 6) % 12,
    };

    bool has_dignity = d.domicile || d.exaltation || d.triplicity || d.term || d.face;
    bool has_debility = d.detriment || d.fall;
    d.peregrine = !has_dignity && !has_debility;

    d.score = (d.domicile ? SCORE_DOMICILE : 0) + (d.exaltation ? SCORE_EXALTATION : 0) +
              (d.triplicity ? SCORE_TRIPLICITY : 0) + (d.term ? SCORE_TERM : 0) +
              (d.face ? SCORE_FACE : 0) + (d.detriment ? SCORE_DETRIMENT : 0) +
              (d.fall ? SCORE_FALL : 0) + (d.peregrine ? SCORE_PEREGRINE : 0);
    return d;
}

/* Soma o peso ao planeta, ignorando PLANET_NONE ou valores fora da faixa. */
static void add_points(int points[PLANET_COUNT], Planet p, int weight)
{
    if (planet_is_valid(p)) {
        points[p] += weight;
    }
}

Almuten dignity_almuten(double longitude, bool diurnal)
{
    Almuten a = {.count = 0, .score = 0};
    if (!isfinite(longitude)) {
        return a;
    }

    PointRulers r = dignity_rulers_at(longitude, diurnal);
    int points[PLANET_COUNT] = {0};
    add_points(points, r.domicile, SCORE_DOMICILE);
    add_points(points, r.exaltation, SCORE_EXALTATION);
    add_points(points, r.triplicity, SCORE_TRIPLICITY);
    add_points(points, r.term, SCORE_TERM);
    add_points(points, r.face, SCORE_FACE);

    for (int p = 0; p < PLANET_COUNT; p++) {
        if (points[p] > a.score) {
            a.score = points[p];
        }
    }
    for (int p = 0; p < PLANET_COUNT; p++) {
        if (points[p] == a.score) {
            a.planets[a.count++] = (Planet)p;
        }
    }
    return a;
}

int dignity_house_of(double longitude, const double cusps[12])
{
    if (!isfinite(longitude)) {
        return 0;
    }
    for (int h = 0; h < 12; h++) {
        double start = cusps[h];
        double span = fmod(cusps[(h + 1) % 12] - start + 360.0, 360.0);
        double offset = fmod(longitude - start + 360.0, 360.0);
        if (offset < span) {
            return h + 1;
        }
    }
    return 0;
}

void dignity_fill_chart(ChartResult *chart)
{
    for (int p = 0; p < PLANET_COUNT; p++) {
        double lon = chart->planets[p].longitude;
        chart->houses[p] = dignity_house_of(lon, chart->cusps);
        chart->joys[p] = chart->houses[p] == table_joy_house((Planet)p);
        chart->planet_rulers[p] = dignity_rulers_at(lon, chart->diurnal);
        chart->dignities[p] = dignity_of((Planet)p, lon, chart->diurnal);
    }
    chart->asc_rulers = dignity_rulers_at(chart->asc, chart->diurnal);
    chart->mc_rulers = dignity_rulers_at(chart->mc, chart->diurnal);
    chart->almuten_asc = dignity_almuten(chart->asc, chart->diurnal);
    chart->almuten_mc = dignity_almuten(chart->mc, chart->diurnal);
}
