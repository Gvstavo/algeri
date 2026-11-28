#include "stars.h"

#include <math.h>

#include "tables/fixed_stars.h"

/* Longitude de um ponto do mapa (Planet ou ChartPoint) já calculado. */
static double point_longitude(const ChartResult *chart, int point)
{
    if (point >= 0 && point < PLANET_COUNT) {
        return chart->planets[point].longitude;
    }
    switch (point) {
    case CHART_POINT_ASC:
        return chart->asc;
    case CHART_POINT_MC:
        return chart->mc;
    case CHART_POINT_DSC:
        return astro_normalize(chart->asc + 180.0);
    case CHART_POINT_IC:
        return astro_normalize(chart->mc + 180.0);
    case CHART_POINT_NORTH_NODE:
        return chart->north_node.longitude;
    case CHART_POINT_SOUTH_NODE:
        return chart->south_node.longitude;
    case CHART_POINT_FORTUNE:
        return chart->parts[PART_FORTUNE];
    default:
        return NAN;
    }
}

double stars_orb_for(double magnitude)
{
    return magnitude <= STAR_FIRST_MAGNITUDE ? STAR_ORB_FIRST_MAGNITUDE : STAR_ORB_DEFAULT;
}

void stars_find_conjunctions(ChartResult *chart)
{
    chart->star_conjunction_count = 0;

    for (int s = 0; s < ASTRO_STAR_COUNT; s++) {
        double orb_allowed = stars_orb_for(chart->stars[s].magnitude);
        for (int point = 0; point < CHART_POINT_COUNT; point++) {
            double d = fabs(astro_normalize(chart->stars[s].longitude -
                                            point_longitude(chart, point)));
            if (d > 180.0) {
                d = 360.0 - d;
            }
            if (!(d <= orb_allowed)) { /* também descarta NaN */
                continue;
            }
            chart->star_conjunctions[chart->star_conjunction_count++] =
                (StarConjunction){.star = s, .point = point, .orb = d};
        }
    }
}
