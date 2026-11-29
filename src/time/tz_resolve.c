/* tm_gmtoff e tm_zone da struct tm (glibc) exigem _DEFAULT_SOURCE. */
#define _DEFAULT_SOURCE

#include "tz_resolve.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* API NetBSD do tzcode, com o prefixo tz_ (RESERVE_STD_EXT_IDS=1). O
   private.h não é um header público, então as declarações ficam aqui. */
typedef struct state *timezone_t;
timezone_t tz_tzalloc(char const *name);
void tz_tzfree(timezone_t tz);
struct tm *tz_localtime_rz(timezone_t tz, time_t const *t, struct tm *tm);

static const char *const zone_names[] = {
#include "tz_zone_names.inc"
};
#define ZONE_COUNT (sizeof zone_names / sizeof zone_names[0])

static int compare_name(const void *key, const void *elem)
{
    return strcmp(key, *(const char *const *)elem);
}

bool tz_id_is_valid(const char *tz_id)
{
    if (tz_id == NULL || strlen(tz_id) > TZ_ID_MAX) {
        return false;
    }
    return bsearch(tz_id, zone_names, ZONE_COUNT, sizeof zone_names[0], compare_name) != NULL;
}

const char *tz_data_version(void)
{
    return ALGEDI_TZ_VERSION;
}

static void set_error(char *err, size_t err_len, const char *msg)
{
    if (err != NULL && err_len > 0) {
        snprintf(err, err_len, "%s", msg);
    }
}

/* Carrega a zona pelo caminho absoluto zoneinfo_dir + "/" + nome. O nome
   precisa ter sido validado (lista de zonas) ou ser constante. */
static timezone_t load_zone(const char *zoneinfo_dir, const char *name)
{
    char path[TZ_DIR_MAX + TZ_ID_MAX + 2];
    snprintf(path, sizeof path, "%.*s/%.*s", TZ_DIR_MAX - 1, zoneinfo_dir, TZ_ID_MAX, name);
    return tz_tzalloc(path);
}

TzStatus tz_context_init(TzContext *ctx, const char *zoneinfo_dir, char *err, size_t err_len)
{
    if (ctx != NULL) {
        ctx->zoneinfo_dir[0] = '\0'; /* falha fechada até o fim */
    }
    if (ctx == NULL || zoneinfo_dir == NULL || zoneinfo_dir[0] != '/') {
        set_error(err, err_len, "zoneinfo: caminho precisa ser absoluto");
        return TZ_ERR_INVALID_INPUT;
    }
    size_t len = strlen(zoneinfo_dir);
    while (len > 1 && zoneinfo_dir[len - 1] == '/') {
        len--;
    }
    if (len >= TZ_DIR_MAX) {
        set_error(err, err_len, "zoneinfo: caminho longo demais");
        return TZ_ERR_INVALID_INPUT;
    }
    memcpy(ctx->zoneinfo_dir, zoneinfo_dir, len);
    ctx->zoneinfo_dir[len] = '\0';

    /* Confere que o diretório tem a zoneinfo gerada pelo zic. */
    timezone_t tz = load_zone(ctx->zoneinfo_dir, "Etc/UTC");
    if (tz == NULL) {
        set_error(err, err_len, "zoneinfo: Etc/UTC não encontrada (rode o build)");
        ctx->zoneinfo_dir[0] = '\0';
        return TZ_ERR_ZONEINFO;
    }
    tz_tzfree(tz);
    return TZ_OK;
}

double tz_unix_to_jd(int64_t utc_unix)
{
    return (double)utc_unix / 86400.0 + 2440587.5;
}

static bool is_leap(int y)
{
    return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
}

static int days_in_month(int y, int m)
{
    static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return m == 2 && is_leap(y) ? 29 : days[m - 1];
}

/* Dias desde 1970-01-01 no calendário gregoriano proleptico (H. Hinnant). */
static int64_t days_from_civil(int64_t y, int m, int d)
{
    y -= m <= 2;
    int64_t era = (y >= 0 ? y : y - 399) / 400;
    int64_t yoe = y - era * 400;
    int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

static bool input_is_valid(const TzInput *in)
{
    if (in->year < TZ_YEAR_MIN || in->year > TZ_YEAR_MAX || in->month < 1 || in->month > 12 ||
        in->day < 1 || in->day > days_in_month(in->year, in->month) || in->hour < 0 ||
        in->hour > 23 || in->minute < 0 || in->minute > 59 || in->second < 0 ||
        in->second > 59 || in->fold < -1 || in->fold > 1) {
        return false;
    }
    if (!isfinite(in->longitude) || in->longitude < -180.0 || in->longitude > 180.0) {
        return false;
    }
    switch (in->mode) {
    case TZ_MODE_AUTO:
    case TZ_MODE_DST:
    case TZ_MODE_STANDARD:
    case TZ_MODE_LMT:
        return true;
    case TZ_MODE_MANUAL:
        return in->manual_offset_sec >= -TZ_MANUAL_OFFSET_MAX &&
               in->manual_offset_sec <= TZ_MANUAL_OFFSET_MAX;
    }
    return false;
}

/* Offset, verão e abreviação da zona no instante t. */
static bool info_at(timezone_t tz, int64_t t, TzOption *opt)
{
    time_t tt = (time_t)t;
    struct tm tm;
    if (tz_localtime_rz(tz, &tt, &tm) == NULL) {
        return false;
    }
    opt->utc_unix = t;
    opt->offset_sec = (int)tm.tm_gmtoff;
    opt->is_dst = tm.tm_isdst > 0;
    opt->source = TZ_SOURCE_TZDATA;
    snprintf(opt->abbr, sizeof opt->abbr, "%s", tm.tm_zone ? tm.tm_zone : "");
    return true;
}

static bool is_lmt(const TzOption *opt)
{
    return strcmp(opt->abbr, "LMT") == 0;
}

static TzOption fixed_option(int64_t local, int offset, TzOffsetSource source, const char *abbr)
{
    TzOption opt = {.utc_unix = local - offset, .offset_sec = offset, .source = source};
    snprintf(opt.abbr, sizeof opt.abbr, "%s", abbr);
    return opt;
}

/*
 * Interpretações da hora local pela tzdata. Os offsets candidatos são os
 * vistos a cada 12 h numa janela de ±48 h; cada um vale se, no instante
 * local − offset, a zona tem de fato esse offset. Devolve o número de
 * interpretações (0 = lacuna), em ordem cronológica.
 */
static int tzdata_candidates(timezone_t tz, int64_t local, TzOption out[2], bool *ok)
{
    enum { STEPS = 9 };
    int offsets[STEPS];
    int n_offsets = 0;
    *ok = true;
    for (int k = 0; k < STEPS; k++) {
        TzOption probe;
        if (!info_at(tz, local + (int64_t)(k - STEPS / 2) * 43200, &probe)) {
            *ok = false;
            return 0;
        }
        bool seen = false;
        for (int i = 0; i < n_offsets; i++) {
            seen = seen || offsets[i] == probe.offset_sec;
        }
        if (!seen) {
            offsets[n_offsets++] = probe.offset_sec;
        }
    }

    int count = 0;
    for (int i = 0; i < n_offsets && count < 2; i++) {
        TzOption opt;
        if (!info_at(tz, local - offsets[i], &opt)) {
            *ok = false;
            return 0;
        }
        if (opt.offset_sec == offsets[i] && !is_lmt(&opt)) {
            out[count++] = opt;
        }
    }
    if (count == 2 && out[0].utc_unix > out[1].utc_unix) {
        TzOption tmp = out[0];
        out[0] = out[1];
        out[1] = tmp;
    }
    return count;
}

/* LMT pela longitude: 240 s por grau, arredondada ao segundo. */
static int lmt_offset(double longitude)
{
    return (int)lround(longitude * 240.0);
}

/*
 * Opções de uma lacuna: o offset de antes e o de depois aplicados à hora. Um
 * lado no trecho LMT da zona usa a LMT da longitude de nascimento, nunca a da
 * cidade de referência da zona.
 */
static bool gap_options(timezone_t tz, int64_t local, double longitude, TzOption out[2])
{
    TzOption before, after;
    if (!info_at(tz, local - 86400, &before) || !info_at(tz, local + 86400, &after)) {
        return false;
    }
    out[0] = before;
    out[0].utc_unix = local - before.offset_sec;
    out[1] = after;
    out[1].utc_unix = local - after.offset_sec;
    for (int i = 0; i < 2; i++) {
        if (is_lmt(&out[i])) {
            out[i] = fixed_option(local, lmt_offset(longitude), TZ_SOURCE_LMT, "LMT");
        }
    }
    return true;
}

/* Offset com (ou sem) verão mais próximo de local, em até um ano. */
static bool nearest_with_dst(timezone_t tz, int64_t local, bool want_dst, TzOption *opt)
{
    for (int week = 0; week <= 53; week++) {
        for (int sign = -1; sign <= 1; sign += 2) {
            TzOption probe;
            if (!info_at(tz, local + sign * (int64_t)week * 7 * 86400, &probe)) {
                return false;
            }
            if (probe.is_dst == want_dst && !is_lmt(&probe)) {
                *opt = probe;
                opt->utc_unix = local - probe.offset_sec;
                return true;
            }
        }
    }
    return false;
}

static TzStatus resolve_with_zone(timezone_t tz, const TzInput *in, int64_t local,
                                  TzResolution *out)
{
    bool forced = in->mode == TZ_MODE_DST || in->mode == TZ_MODE_STANDARD;
    bool want_dst = in->mode == TZ_MODE_DST;

    /* Antes da hora padrão (trecho LMT da zona): LMT da cidade de nascimento.
       Os modos forçados procuram o offset mais próximo fora do trecho LMT. */
    TzOption lmt;
    int offset = lmt_offset(in->longitude);
    if (!info_at(tz, local - offset, &lmt)) {
        return TZ_ERR_ZONEINFO;
    }
    if (is_lmt(&lmt)) {
        out->outcome = TZ_RESOLVED;
        if (forced) {
            if (!nearest_with_dst(tz, local, want_dst, &out->result)) {
                return TZ_ERR_NOT_AVAILABLE;
            }
        } else {
            out->result = fixed_option(local, offset, TZ_SOURCE_LMT, "LMT");
        }
        out->has_result = true;
        return TZ_OK;
    }

    bool ok;
    TzOption cand[2];
    int n = tzdata_candidates(tz, local, cand, &ok);
    if (!ok) {
        return TZ_ERR_ZONEINFO;
    }
    if (n == 1) {
        out->outcome = TZ_RESOLVED;
        out->option_count = 1;
        out->options[0] = cand[0];
    } else {
        out->outcome = n == 0 ? TZ_GAP : TZ_AMBIGUOUS;
        if (n == 0 && !gap_options(tz, local, in->longitude, cand)) {
            return TZ_ERR_ZONEINFO;
        }
        out->option_count = 2;
        out->options[0] = cand[0];
        out->options[1] = cand[1];
    }

    if (forced) {
        for (int i = 0; i < out->option_count; i++) {
            if (out->options[i].is_dst == want_dst) {
                out->has_result = true;
                out->result = out->options[i];
                return TZ_OK;
            }
        }
        if (!nearest_with_dst(tz, local, want_dst, &out->result)) {
            return TZ_ERR_NOT_AVAILABLE;
        }
        out->has_result = true;
        return TZ_OK;
    }

    if (out->outcome == TZ_RESOLVED) {
        out->has_result = true;
        out->result = out->options[0];
    } else if (in->fold >= 0) {
        out->has_result = true;
        out->result = out->options[in->fold];
    }
    return TZ_OK;
}

TzStatus tz_resolve(const TzContext *ctx, const TzInput *in, TzResolution *out)
{
    if (out != NULL) {
        memset(out, 0, sizeof *out);
    }
    if (ctx == NULL || in == NULL || out == NULL || !input_is_valid(in)) {
        return TZ_ERR_INVALID_INPUT;
    }
    int64_t local = tz_local_seconds(in);

    if (in->mode == TZ_MODE_MANUAL) {
        out->has_result = true;
        out->result = fixed_option(local, in->manual_offset_sec, TZ_SOURCE_MANUAL, "");
        return TZ_OK;
    }
    if (in->mode == TZ_MODE_LMT) {
        out->has_result = true;
        out->result = fixed_option(local, lmt_offset(in->longitude), TZ_SOURCE_LMT, "LMT");
        return TZ_OK;
    }

    /* Só um tz_id da lista entra no caminho (nunca path traversal). */
    if (!tz_id_is_valid(in->tz_id)) {
        return TZ_ERR_UNKNOWN_ZONE;
    }
    if (ctx->zoneinfo_dir[0] != '/') {
        return TZ_ERR_ZONEINFO;
    }
    timezone_t tz = load_zone(ctx->zoneinfo_dir, in->tz_id);
    if (tz == NULL) {
        return TZ_ERR_ZONEINFO;
    }
    TzStatus status = resolve_with_zone(tz, in, local, out);
    tz_tzfree(tz);
    if (status != TZ_OK) {
        memset(out, 0, sizeof *out);
    }
    return status;
}

int64_t tz_local_seconds(const TzInput *in)
{
    return days_from_civil(in->year, in->month, in->day) * 86400 + in->hour * 3600 + in->minute * 60 +
           in->second;
}
