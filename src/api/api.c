#define _POSIX_C_SOURCE 200809L /* gmtime_r */

#include "api.h"
#include "api_internal.h"

#include <math.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "astro_core.h"
#include "cJSON.h"
#include "chart_json.h"
#include "db.h"
#include "geo_repo.h"
#include "tz_resolve.h"

#define FIELD_MAX 64
#define NAME_MAX_CHARS 200
#define QUERY_VALUE_MAX 256

/* --- respostas -------------------------------------------------------- */

void respond(ApiResponse *res, int status, cJSON *json)
{
    res->status = status;
    res->body = json ? cJSON_PrintUnformatted(json) : NULL;
    cJSON_Delete(json);
    if (res->body == NULL) {
        res->status = 500;
        res->body = strdup("{\"error\":{\"code\":\"internal\",\"message\":\"Erro interno.\"}}");
    }
}

cJSON *error_object(const char *code, const char *message, cJSON **inner)
{
    cJSON *root = cJSON_CreateObject();
    cJSON *err = cJSON_AddObjectToObject(root, "error");
    cJSON_AddStringToObject(err, "code", code);
    cJSON_AddStringToObject(err, "message", message);
    if (inner) {
        *inner = err;
    }
    return root;
}

void respond_error(ApiResponse *res, int status, const char *code, const char *message)
{
    respond(res, status, error_object(code, message, NULL));
}

void respond_field(ApiResponse *res, const char *field, const char *message)
{
    cJSON *err;
    cJSON *root = error_object("invalid_field", message, &err);
    cJSON_AddStringToObject(err, "field", field);
    respond(res, 400, root);
}

void respond_empty(ApiResponse *res, int status)
{
    res->status = status;
    res->body = strdup("");
    if (res->body == NULL) {
        respond(res, 500, NULL);
    }
}

void api_response_free(ApiResponse *res)
{
    if (res) {
        free(res->body);
        res->body = NULL;
        if (res->release) {
            res->release(res->release_ctx);
            res->release = NULL;
        }
    }
}

/* --- leitura de valores ---------------------------------------------- */

static bool is_integer(const cJSON *n, double min, double max)
{
    return cJSON_IsNumber(n) && isfinite(n->valuedouble) && n->valuedouble == floor(n->valuedouble) &&
           n->valuedouble >= min && n->valuedouble <= max;
}

static bool is_number_in(const cJSON *n, double min, double max)
{
    return cJSON_IsNumber(n) && isfinite(n->valuedouble) && n->valuedouble >= min &&
           n->valuedouble <= max;
}

static bool read_fixed(const char **p, int digits, int *out)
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
    *out = v;
    return true;
}

static bool parse_date(const char *s, int *y, int *m, int *d)
{
    const char *p = s;
    return s && read_fixed(&p, 4, y) && *p++ == '-' && read_fixed(&p, 2, m) && *p++ == '-' &&
           read_fixed(&p, 2, d) && *p == '\0';
}

static bool parse_time(const char *s, int *h, int *mi, int *sec)
{
    const char *p = s;
    *sec = 0;
    if (!s || !read_fixed(&p, 2, h) || *p++ != ':' || !read_fixed(&p, 2, mi)) {
        return false;
    }
    if (*p == ':') {
        p++;
        if (!read_fixed(&p, 2, sec)) {
            return false;
        }
    }
    return *p == '\0' && *h < 24 && *mi < 60 && *sec < 60;
}

/* Decimal estrito: sem nan/inf/hex nem lixo no fim. */
static bool parse_decimal(const char *s, double *out)
{
    if (s == NULL || *s == '\0' || strlen(s) > 32) {
        return false;
    }
    for (const char *p = s; *p; p++) {
        if (!((*p >= '0' && *p <= '9') || *p == '-' || *p == '+' || *p == '.')) {
            return false;
        }
    }
    char *end;
    double v = strtod(s, &end);
    if (*end != '\0' || !isfinite(v)) {
        return false;
    }
    *out = v;
    return true;
}

bool parse_int_strict(const char *s, long min, long max, long *out)
{
    if (s == NULL || *s == '\0' || strlen(s) > 12) {
        return false;
    }
    const char *p = (*s == '-' || *s == '+') ? s + 1 : s;
    if (*p == '\0') {
        return false;
    }
    for (; *p; p++) {
        if (*p < '0' || *p > '9') {
            return false;
        }
    }
    long v = strtol(s, NULL, 10);
    if (v < min || v > max) {
        return false;
    }
    *out = v;
    return true;
}

static int hexval(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/*
 * Valor de key na query string (form-urlencoded). 1: achou; 0: ausente;
 * -1: malformado (escape inválido, NUL, longo demais ou chave repetida).
 */
int query_get(const char *query, const char *key, char *out, size_t out_len)
{
    int found = 0;
    size_t klen = strlen(key);
    const char *p = query ? query : "";
    while (*p) {
        const char *amp = strchr(p, '&');
        size_t len = amp ? (size_t)(amp - p) : strlen(p);
        if (len > klen && p[klen] == '=' && strncmp(p, key, klen) == 0) {
            if (found) {
                return -1;
            }
            found = 1;
            size_t o = 0;
            for (size_t i = klen + 1; i < len; i++) {
                char c = p[i];
                if (c == '+') {
                    c = ' ';
                } else if (c == '%') {
                    int hi = i + 2 < len ? hexval(p[i + 1]) : -1;
                    int lo = i + 2 < len ? hexval(p[i + 2]) : -1;
                    if (hi < 0 || lo < 0 || (hi == 0 && lo == 0)) {
                        return -1;
                    }
                    c = (char)(hi * 16 + lo);
                    i += 2;
                }
                if (o + 1 >= out_len) {
                    return -1;
                }
                out[o++] = c;
            }
            out[o] = '\0';
        }
        p += len;
        if (*p == '&') {
            p++;
        }
    }
    return found;
}

/* --- TimeResolution ---------------------------------------------------- */

/* Tabelas únicas de texto dos enums do fuso (API e banco usam as mesmas). */
static const char *const mode_ids[] = {"auto", "dst", "standard", "lmt", "manual"};
static const char *const source_ids[] = {"tzdata", "lmt", "manual"};
_Static_assert(sizeof mode_ids / sizeof mode_ids[0] == TZ_MODE_MANUAL + 1, "mode_ids e TzMode");
_Static_assert(sizeof source_ids / sizeof source_ids[0] == TZ_SOURCE_MANUAL + 1, "source_ids e TzOffsetSource");

const char *tz_mode_id(TzMode m)
{
    return mode_ids[m];
}

const char *source_id(TzOffsetSource s)
{
    return source_ids[s];
}

bool source_from(const char *s, TzOffsetSource *out)
{
    for (size_t i = 0; i < sizeof source_ids / sizeof source_ids[0]; i++) {
        if (strcmp(s, source_ids[i]) == 0) {
            *out = (TzOffsetSource)i;
            return true;
        }
    }
    return false;
}

/* "UTC−03:00" (sinal U+2212), com segundos se houver; prefixo LMT, sufixos. */
static void offset_label(const TzOption *o, char *out, size_t len)
{
    int off = o->offset_sec;
    int a = abs(off);
    char hms[16];
    if (a % 60) {
        snprintf(hms, sizeof hms, "%02d:%02d:%02d", a / 3600, a / 60 % 60, a % 60);
    } else {
        snprintf(hms, sizeof hms, "%02d:%02d", a / 3600, a / 60 % 60);
    }
    snprintf(out, len, "%sUTC%s%s%s%s", o->source == TZ_SOURCE_LMT ? "LMT " : "",
             off < 0 ? "−" : "+", hms, o->source == TZ_SOURCE_MANUAL ? " (manual)" : "",
             o->is_dst ? " · horário de verão" : "");
}

static cJSON *option_json(const TzOption *o)
{
    cJSON *j = cJSON_CreateObject();
    char utc[32];
    time_t t = (time_t)o->utc_unix;
    struct tm tm;
    gmtime_r(&t, &tm);
    strftime(utc, sizeof utc, "%Y-%m-%dT%H:%M:%SZ", &tm);
    cJSON_AddStringToObject(j, "utc", utc);
    cJSON_AddNumberToObject(j, "jd_ut", tz_unix_to_jd(o->utc_unix));
    cJSON_AddNumberToObject(j, "offset_sec", o->offset_sec);
    cJSON_AddBoolToObject(j, "is_dst", o->is_dst);
    cJSON_AddStringToObject(j, "source", source_id(o->source));
    cJSON_AddStringToObject(j, "abbr", o->abbr);
    char label[64];
    offset_label(o, label, sizeof label);
    cJSON_AddStringToObject(j, "label", label);
    return j;
}

cJSON *time_json(const TzInput *in, const TzResolution *r)
{
    cJSON *j = cJSON_CreateObject();
    cJSON_AddStringToObject(j, "tz_id", in->tz_id ? in->tz_id : "");
    cJSON_AddStringToObject(j, "tzdata_version", tz_data_version());
    cJSON_AddStringToObject(j, "outcome",
                            r->outcome == TZ_GAP ? "gap" : r->outcome == TZ_AMBIGUOUS ? "ambiguous"
                                                                                    : "resolved");
    if (r->has_result) {
        cJSON_AddItemToObject(j, "result", option_json(&r->result));
    } else {
        cJSON_AddNullToObject(j, "result");
    }
    cJSON *opts = cJSON_AddArrayToObject(j, "options");
    if (r->outcome != TZ_RESOLVED) {
        for (int i = 0; i < r->option_count; i++) {
            cJSON_AddItemToArray(opts, option_json(&r->options[i]));
        }
    }
    cJSON *warn = cJSON_AddArrayToObject(j, "warnings");
    /* Modo forçado que usou o offset de outra data. */
    bool forced = in->mode == TZ_MODE_DST || in->mode == TZ_MODE_STANDARD;
    if (forced && r->has_result) {
        bool among = false;
        for (int i = 0; i < r->option_count; i++) {
            among = among || (r->options[i].offset_sec == r->result.offset_sec &&
                              r->options[i].utc_unix == r->result.utc_unix);
        }
        if (!among) {
            cJSON_AddItemToArray(warn, cJSON_CreateString("borrowed_offset"));
        }
    }
    return j;
}

bool mode_from(const char *s, TzMode *m)
{
    for (size_t i = 0; i < sizeof mode_ids / sizeof mode_ids[0]; i++) {
        if (strcmp(s, mode_ids[i]) == 0) {
            *m = (TzMode)i;
            return true;
        }
    }
    return false;
}

/* Responde o erro de um TzStatus (docs/api.md); true se respondeu, false em TZ_OK. */
bool respond_tz_status(ApiResponse *res, TzStatus st, const char *tz_field)
{
    switch (st) {
    case TZ_OK:
        return false;
    case TZ_ERR_INVALID_INPUT:
        respond_field(res, "date", "Data, hora ou fuso inválidos.");
        return true;
    case TZ_ERR_UNKNOWN_ZONE:
        respond_field(res, tz_field, "Fuso horário desconhecido.");
        return true;
    case TZ_ERR_NOT_AVAILABLE:
        respond_error(res, 422, "time_mode_unavailable",
                      "Não há essa opção de fuso nessa data (nem a menos de um ano).");
        return true;
    case TZ_ERR_ZONEINFO:
        break;
    }
    fprintf(stderr, "api: zoneinfo indisponível\n");
    respond_error(res, 500, "internal", "Erro interno.");
    return true;
}

/* --- GET /api/time/resolve -------------------------------------------- */

static void handle_time_resolve(Api *api, const ApiRequest *req, ApiResponse *res)
{
    char date[16], timev[16], tz[TZ_ID_MAX + 1], lon[40], mode[16] = "auto", fold[8], manual[16];
    TzInput in = {.fold = -1, .mode = TZ_MODE_AUTO};
    double longitude;
    long n;
    if (query_get(req->query, "date", date, sizeof date) != 1 ||
        !parse_date(date, &in.year, &in.month, &in.day)) {
        respond_field(res, "date", "Data inválida (use AAAA-MM-DD).");
        return;
    }
    if (query_get(req->query, "time", timev, sizeof timev) != 1 ||
        !parse_time(timev, &in.hour, &in.minute, &in.second)) {
        respond_field(res, "time", "Hora inválida (use HH:MM ou HH:MM:SS).");
        return;
    }
    if (query_get(req->query, "longitude", lon, sizeof lon) != 1 || !parse_decimal(lon, &longitude) ||
        longitude < -180 || longitude > 180) {
        respond_field(res, "longitude", "Longitude inválida.");
        return;
    }
    in.longitude = longitude;
    int has_mode = query_get(req->query, "mode", mode, sizeof mode);
    if (has_mode < 0 || !mode_from(mode, &in.mode)) {
        respond_field(res, "mode", "Modo de fuso inválido.");
        return;
    }
    int has_tz = query_get(req->query, "tz_id", tz, sizeof tz);
    /* Como no BirthInput: obrigatório fora do manual e validado sempre que vier. */
    if (has_tz < 0 || (has_tz == 0 && in.mode != TZ_MODE_MANUAL) || (has_tz == 1 && !tz_id_is_valid(tz))) {
        respond_field(res, "tz_id", "Fuso horário desconhecido.");
        return;
    }
    in.tz_id = has_tz == 1 ? tz : NULL;
    int has_fold = query_get(req->query, "fold", fold, sizeof fold);
    if (has_fold < 0 || (has_fold == 1 && !parse_int_strict(fold, 0, 1, &n))) {
        respond_field(res, "fold", "Escolha inválida (0 ou 1).");
        return;
    }
    if (has_fold == 1) {
        in.fold = (int)n;
    }
    int has_manual = query_get(req->query, "manual_offset_sec", manual, sizeof manual);
    if (has_manual < 0 || (has_manual == 1 && !parse_int_strict(manual, -TZ_MANUAL_OFFSET_MAX, TZ_MANUAL_OFFSET_MAX, &n)) ||
        (in.mode == TZ_MODE_MANUAL && has_manual != 1)) {
        respond_field(res, "manual_offset_sec", "Offset manual inválido.");
        return;
    }
    if (has_manual == 1) {
        in.manual_offset_sec = (int)n;
    }

    TzResolution r;
    if (respond_tz_status(res, tz_resolve(&api->tz, &in, &r), "tz_id")) {
        return;
    }
    respond(res, 200, time_json(&in, &r));
}

/* --- POST /api/charts/compute ----------------------------------------- */

bool parse_parts(const cJSON *parts, unsigned *mask)
{
    if (!cJSON_IsArray(parts) || cJSON_GetArraySize(parts) > PART_COUNT) {
        return false;
    }
    const cJSON *p;
    cJSON_ArrayForEach(p, parts)
    {
        int id = cJSON_IsString(p) ? chart_part_from_id(p->valuestring, strlen(p->valuestring)) : -1;
        if (id < 0 || !(PARTS_OPTIONAL & PART_BIT(id))) {
            return false;
        }
        *mask |= PART_BIT(id);
    }
    return true;
}

bool parse_moieties(const cJSON *moi, double out[PLANET_COUNT])
{
    if (!cJSON_IsObject(moi) || cJSON_GetArraySize(moi) != PLANET_COUNT) {
        return false;
    }
    for (int i = 0; i < PLANET_COUNT; i++) {
        const cJSON *v = cJSON_GetObjectItemCaseSensitive(moi, chart_planet_id(i));
        if (!is_number_in(v, 0, ASTRO_MAX_MOIETY) || v->valuedouble <= 0) {
            return false;
        }
        out[i] = v->valuedouble;
    }
    return true;
}

/* Lê o BirthInput (docs/api.md). Devolve o campo inválido, ou NULL. */
const char *parse_birth(const cJSON *root, BirthParsed *b, const char **why)
{
    memset(b, 0, sizeof *b);
    b->tz.fold = -1;
    b->chart.node_type = NODE_TRUE;
    *why = "Valor inválido.";
    if (!cJSON_IsObject(root)) {
        return "body";
    }
    const cJSON *date = cJSON_GetObjectItemCaseSensitive(root, "date");
    if (!cJSON_IsString(date) || !parse_date(date->valuestring, &b->tz.year, &b->tz.month, &b->tz.day)) {
        *why = "Data inválida (use AAAA-MM-DD).";
        return "date";
    }
    const cJSON *t = cJSON_GetObjectItemCaseSensitive(root, "time");
    if (!cJSON_IsString(t) || !parse_time(t->valuestring, &b->tz.hour, &b->tz.minute, &b->tz.second)) {
        *why = "Hora inválida (use HH:MM ou HH:MM:SS).";
        return "time";
    }

    const cJSON *place = cJSON_GetObjectItemCaseSensitive(root, "place");
    if (!cJSON_IsObject(place)) {
        return "place";
    }
    const cJSON *lat = cJSON_GetObjectItemCaseSensitive(place, "latitude");
    const cJSON *lon = cJSON_GetObjectItemCaseSensitive(place, "longitude");
    const cJSON *tz = cJSON_GetObjectItemCaseSensitive(place, "tz_id");
    const cJSON *name = cJSON_GetObjectItemCaseSensitive(place, "name");
    const cJSON *city = cJSON_GetObjectItemCaseSensitive(place, "city_id");
    if (!is_number_in(lat, -90, 90)) {
        return "place.latitude";
    }
    if (!is_number_in(lon, -180, 180)) {
        return "place.longitude";
    }
    if (city && !cJSON_IsNull(city) && !is_integer(city, 1, 1e12)) {
        return "place.city_id";
    }
    if (name && !cJSON_IsNull(name) &&
        (!cJSON_IsString(name) || auth_text_length(name->valuestring) < 0 ||
         auth_text_length(name->valuestring) > NAME_MAX_CHARS)) {
        *why = "Nome do local inválido ou com mais de 200 caracteres.";
        return "place.name";
    }
    if (cJSON_IsString(name)) {
        snprintf(b->place_name, sizeof b->place_name, "%s", name->valuestring);
    }
    b->city_id = cJSON_IsNumber(city) ? (int64_t)city->valuedouble : 0;
    b->chart.latitude = lat->valuedouble;
    b->chart.longitude = lon->valuedouble;
    b->tz.longitude = lon->valuedouble;

    const cJSON *tzs = cJSON_GetObjectItemCaseSensitive(root, "time_zone");
    b->tz.mode = TZ_MODE_AUTO;
    if (tzs && !cJSON_IsNull(tzs)) {
        if (!cJSON_IsObject(tzs)) {
            return "time_zone";
        }
        const cJSON *mode = cJSON_GetObjectItemCaseSensitive(tzs, "mode");
        const cJSON *fold = cJSON_GetObjectItemCaseSensitive(tzs, "fold");
        const cJSON *man = cJSON_GetObjectItemCaseSensitive(tzs, "manual_offset_sec");
        if (mode && (!cJSON_IsString(mode) || !mode_from(mode->valuestring, &b->tz.mode))) {
            return "time_zone.mode";
        }
        if (fold && !cJSON_IsNull(fold)) {
            if (!is_integer(fold, 0, 1)) {
                return "time_zone.fold";
            }
            b->tz.fold = (int)fold->valuedouble;
        }
        if (man && !cJSON_IsNull(man)) {
            if (!is_integer(man, -TZ_MANUAL_OFFSET_MAX, TZ_MANUAL_OFFSET_MAX)) {
                return "time_zone.manual_offset_sec";
            }
            b->tz.manual_offset_sec = (int)man->valuedouble;
        } else if (b->tz.mode == TZ_MODE_MANUAL) {
            return "time_zone.manual_offset_sec";
        }
    }
    if (b->tz.mode != TZ_MODE_MANUAL || cJSON_IsString(tz)) {
        if (!cJSON_IsString(tz) || strlen(tz->valuestring) > TZ_ID_MAX ||
            !tz_id_is_valid(tz->valuestring)) {
            *why = "Fuso horário desconhecido.";
            return "place.tz_id";
        }
        memcpy(b->tz_id, tz->valuestring, strlen(tz->valuestring) + 1);
        b->tz.tz_id = b->tz_id;
    }

    const cJSON *opts = cJSON_GetObjectItemCaseSensitive(root, "options");
    if (opts && !cJSON_IsNull(opts)) {
        if (!cJSON_IsObject(opts)) {
            return "options";
        }
        const cJSON *node = cJSON_GetObjectItemCaseSensitive(opts, "node_type");
        if (node && !cJSON_IsNull(node)) {
            if (cJSON_IsString(node) && strcmp(node->valuestring, "mean") == 0) {
                b->chart.node_type = NODE_MEAN;
            } else if (!cJSON_IsString(node) || strcmp(node->valuestring, "true") != 0) {
                return "options.node_type";
            }
        }
        const cJSON *parts = cJSON_GetObjectItemCaseSensitive(opts, "parts");
        if (parts && !cJSON_IsNull(parts) && !parse_parts(parts, &b->chart.optional_parts)) {
            return "options.parts";
        }
        const cJSON *moi = cJSON_GetObjectItemCaseSensitive(opts, "moieties");
        if (moi && !cJSON_IsNull(moi)) {
            if (!parse_moieties(moi, b->chart.moieties)) {
                return "options.moieties";
            }
            b->chart.custom_moieties = true;
        }
    }
    return NULL;
}

bool resolve_birth(Api *api, BirthParsed *b, TzResolution *r, ApiResponse *res)
{
    b->tz.tz_id = b->tz_id[0] ? b->tz_id : NULL; /* o ponteiro não sobrevive a cópias */
    if (respond_tz_status(res, tz_resolve(&api->tz, &b->tz, r), "place.tz_id")) {
        return false;
    }
    if (!r->has_result) {
        cJSON *err;
        bool gap = r->outcome == TZ_GAP;
        cJSON *out = error_object(gap ? "time_gap" : "time_ambiguous",
                                  gap ? "Essa hora não existiu (início do horário de verão). Escolha uma das opções."
                                      : "Essa hora aconteceu duas vezes (fim do horário de verão). Escolha uma das opções.",
                                  &err);
        cJSON_AddItemToObject(err, "time", time_json(&b->tz, r));
        respond(res, 409, out);
        return false;
    }
    return true;
}

cJSON *compute_chart_json(Api *api, ChartInput *in, int64_t utc_unix, const char *date_field, ApiResponse *res)
{
    /* Fila do cálculo: acima do limite, 503 em vez de enfileirar sem fim. */
    if (atomic_fetch_add(&api->pending, 1) >= api->max_pending) {
        atomic_fetch_sub(&api->pending, 1);
        respond_error(res, 503, "busy", "Servidor ocupado. Tente de novo em instantes.");
        return NULL;
    }
    in->jd_ut = tz_unix_to_jd(utc_unix);
    ChartResult *chart = malloc(sizeof *chart);
    char err[ASTRO_ERR_LEN] = "";
    AstroStatus st = chart ? astro_compute(in, chart, err, sizeof err) : ASTRO_ERR_EPHEMERIS;
    atomic_fetch_sub(&api->pending, 1);
    if (st != ASTRO_OK) {
        free(chart);
        if (st == ASTRO_ERR_INVALID_INPUT) {
            respond_field(res, date_field, "Data fora do período suportado (1800–2399).");
            return NULL;
        }
        fprintf(stderr, "api: astro_compute: %s\n", err);
        respond_error(res, 500, "internal", "Erro interno.");
        return NULL;
    }
    cJSON *out = chart_json(in, chart);
    free(chart);
    if (out == NULL) {
        respond_error(res, 500, "internal", "Erro interno.");
    }
    return out;
}

static void handle_compute(Api *api, const ApiRequest *req, ApiResponse *res)
{
    if (!is_json(req->content_type)) {
        respond_error(res, 415, "unsupported_media_type", "Envie Content-Type: application/json.");
        return;
    }
    cJSON *root = cJSON_ParseWithLength(req->body ? req->body : "", req->body_len);
    if (root == NULL) {
        respond_error(res, 400, "invalid_json", "JSON inválido.");
        return;
    }
    BirthParsed b;
    const char *why;
    const char *field = parse_birth(root, &b, &why);
    cJSON_Delete(root);
    if (field) {
        respond_field(res, field, why);
        return;
    }
    TzResolution r;
    if (!resolve_birth(api, &b, &r, res)) {
        return;
    }
    cJSON *chart = compute_chart_json(api, &b.chart, r.result.utc_unix, "date", res);
    if (chart == NULL) {
        return;
    }
    cJSON *out = cJSON_CreateObject();
    cJSON_AddItemToObject(out, "time", time_json(&b.tz, &r));
    cJSON_AddItemToObject(out, "chart", chart);
    respond(res, 200, out);
}

/* --- GET /api/geo/search ------------------------------------------------ */

static void handle_geo_search(Api *api, const ApiRequest *req, ApiResponse *res)
{
    char q[GEO_MAX_QUERY_BYTES + 1], lim[8];
    long limit = 10;
    int has_q = query_get(req->query, "q", q, sizeof q);
    if (has_q != 1) {
        respond_field(res, "q", "Digite ao menos 2 letras (até 100 bytes).");
        return;
    }
    int has_limit = query_get(req->query, "limit", lim, sizeof lim);
    if (has_limit < 0 || (has_limit == 1 && !parse_int_strict(lim, 1, GEO_MAX_RESULTS, &limit))) {
        respond_field(res, "limit", "Limite inválido (1–50).");
        return;
    }
    sqlite3 *db;
    DbPoolStatus ps = db_pool_take(api->geo, &db);
    if (ps != DB_POOL_OK) {
        if (ps == DB_POOL_OPEN_FAILED) {
            fprintf(stderr, "api: falha ao abrir o geo.db\n");
        }
        respond_error(res, 500, "internal", "Erro interno.");
        return;
    }
    GeoCity *cities = calloc((size_t)limit, sizeof *cities);
    int count = 0;
    GeoStatus st = cities ? geo_search(db, q, (int)limit, cities, &count) : GEO_ERR_DB;
    db_pool_give(api->geo, db);
    if (st != GEO_OK) {
        free(cities);
        if (st == GEO_ERR_INVALID_QUERY) {
            respond_field(res, "q", "Digite ao menos 2 letras (até 100 bytes).");
            return;
        }
        if (st == GEO_ERR_TIMEOUT) {
            respond_error(res, 503, "timeout", "A busca demorou demais. Refine o texto.");
            return;
        }
        fprintf(stderr, "api: geo_search falhou\n");
        respond_error(res, 500, "internal", "Erro interno.");
        return;
    }
    cJSON *out = cJSON_CreateObject();
    cJSON *arr = cJSON_AddArrayToObject(out, "cities");
    for (int i = 0; i < count; i++) {
        const GeoCity *c = &cities[i];
        cJSON *j = cJSON_CreateObject();
        cJSON_AddNumberToObject(j, "id", (double)c->id);
        cJSON_AddStringToObject(j, "name", c->name);
        cJSON_AddStringToObject(j, "admin1", c->admin1);
        cJSON_AddStringToObject(j, "country_code", c->country_code);
        cJSON_AddStringToObject(j, "country", c->country);
        cJSON_AddNumberToObject(j, "latitude", c->latitude);
        cJSON_AddNumberToObject(j, "longitude", c->longitude);
        cJSON_AddNumberToObject(j, "population", (double)c->population);
        cJSON_AddStringToObject(j, "tz_id", c->timezone);
        cJSON_AddItemToArray(arr, j);
    }
    free(cities);
    respond(res, 200, out);
}

/* --- GET /api/meta ------------------------------------------------------ */

static void handle_meta(Api *api, ApiResponse *res)
{
    cJSON *out = cJSON_CreateObject();
    char eph[64];
    snprintf(eph, sizeof eph, "Swiss Ephemeris %s", astro_ephemeris_version());
    cJSON_AddStringToObject(out, "version", astro_core_version());
    cJSON_AddStringToObject(out, "tzdata_version", tz_data_version());
    cJSON_AddStringToObject(out, "ephemeris", eph);
    if (api->source_url[0]) {
        cJSON_AddStringToObject(out, "source_url", api->source_url);
    } else {
        cJSON_AddNullToObject(out, "source_url");
    }
    cJSON_AddStringToObject(out, "geonames_import", api->geo_import_date);
    respond(res, 200, out);
}

/* --- roteamento ---------------------------------------------------------- */

bool is_json(const char *ct)
{
    if (ct == NULL) {
        return false;
    }
    size_t n = strlen("application/json");
    return strncmp(ct, "application/json", n) == 0 && (ct[n] == '\0' || ct[n] == ';');
}

void api_handle(Api *api, const ApiRequest *req, ApiResponse *res)
{
    res->status = 500;
    res->body = NULL;
    res->headers[0] = '\0';
    res->release = NULL;
    res->release_ctx = NULL;
    if ((strncmp(req->path, "/api/auth/", 10) == 0 || strncmp(req->path, "/api/account", 12) == 0) &&
        api_auth_route(api, req, res)) {
        return;
    }
    if (strcmp(req->path, "/api/charts/compute") != 0 &&
        (strncmp(req->path, "/api/charts", 11) == 0 || strncmp(req->path, "/api/notes", 10) == 0) &&
        api_data_route(api, req, res)) {
        return;
    }
    bool get = strcmp(req->method, "GET") == 0 || strcmp(req->method, "HEAD") == 0;
    bool post = strcmp(req->method, "POST") == 0;
    if (strcmp(req->path, "/api/charts/compute") == 0 && post) {
        handle_compute(api, req, res);
        return;
    }
    if (strcmp(req->path, "/api/geo/search") == 0 && get) {
        handle_geo_search(api, req, res);
        return;
    }
    if (strcmp(req->path, "/api/time/resolve") == 0 && get) {
        handle_time_resolve(api, req, res);
        return;
    }
    if (strcmp(req->path, "/api/meta") == 0 && get) {
        handle_meta(api, res);
        return;
    }
    respond_error(res, 404, "not_found", "Recurso não encontrado.");
}

/* --- ciclo de vida ------------------------------------------------------- */

Api *api_create(const ApiOptions *o, char *err, size_t err_len)
{
    if (o == NULL || o->zoneinfo_dir == NULL || o->geo_db == NULL ||
        strlen(o->geo_db) >= TZ_DIR_MAX || o->geo_connections < 1 || o->geo_connections > DB_POOL_MAX) {
        snprintf(err, err_len, "api: opções inválidas");
        return NULL;
    }
    Api *api = calloc(1, sizeof *api);
    if (api == NULL) {
        snprintf(err, err_len, "api: sem memória");
        return NULL;
    }
    if (tz_context_init(&api->tz, o->zoneinfo_dir, err, err_len) != TZ_OK) {
        free(api);
        return NULL;
    }
    snprintf(api->geo_db, sizeof api->geo_db, "%s", o->geo_db);
    snprintf(api->source_url, sizeof api->source_url, "%s", o->source_url ? o->source_url : "");
    api->max_pending = o->max_pending_compute > 0 ? o->max_pending_compute : 6;
    api->geo = db_pool_create(api->geo_db, o->geo_connections, geo_repo_open, geo_repo_close);
    /* Confere o geo.db na partida (existência e versão do esquema). */
    sqlite3 *db = NULL;
    if (api->geo == NULL || db_pool_take(api->geo, &db) != DB_POOL_OK) {
        snprintf(err, err_len,
                 "api: geo.db ausente ou de outra versão em %.200s (gere com o import_geonames)",
                 api->geo_db);
        api_destroy(api);
        return NULL;
    }
    geo_repo_import_date(db, api->geo_import_date, sizeof api->geo_import_date);
    db_pool_give(api->geo, db);
    if (!api_auth_init(api, o, err, err_len)) {
        api_destroy(api);
        return NULL;
    }
    return api;
}

void api_destroy(Api *api)
{
    if (api == NULL) {
        return;
    }
    db_pool_destroy(api->geo);
    db_pool_destroy(api->data);
    if (api->auth_ready) {
        mtx_destroy(&api->register_lock);
    }
    free(api);
}
