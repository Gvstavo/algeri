/* Rotas de /api/charts e /api/notes (decisão 0014). Todas exigem sessão. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "api_internal.h"
#include "chart_json.h"
#include "data_repo.h"

#define CHART_QUOTA 1000
#define NOTE_QUOTA 5000
#define NAME_MAX_CHARS 200
#define BODY_MAX_BYTES 32768
#define LIST_MAX 100
#define LIST_DEFAULT 50


/* --- utilidades ----------------------------------------------------------- */

/* Texto livre de nota: UTF-8 válido; controles só \t, \n e \r. */
static bool body_ok(const char *s)
{
    size_t n = strlen(s);
    if (n > BODY_MAX_BYTES) {
        return false;
    }
    char *copy = malloc(n + 1);
    if (copy == NULL) {
        return false;
    }
    for (size_t i = 0; i <= n; i++) {
        copy[i] = (s[i] == '\t' || s[i] == '\n' || s[i] == '\r') ? ' ' : s[i];
    }
    bool ok = auth_text_length(copy) >= 0;
    free(copy);
    return ok;
}

static bool text_ok(const char *s, long min, long max)
{
    long n = s ? auth_text_length(s) : -1;
    return n >= min && n <= max;
}

/* Lê cursor (opcional, cursor com DATA_CURSOR_LEN + 2 bytes) e limit. */
static void parse_cursor_limit(const ApiRequest *req, ApiResponse *res, char *cursor, long *limit, bool *ok)
{
    char lim[8];
    *ok = false;
    int has_cursor = query_get(req->query, "cursor", cursor, DATA_CURSOR_LEN + 2);
    if (has_cursor < 0 || (has_cursor == 1 && !data_cursor_is_valid(cursor))) {
        respond_field(res, "cursor", "Cursor inválido.");
        return;
    }
    if (has_cursor != 1) {
        cursor[0] = '\0';
    }
    int has_limit = query_get(req->query, "limit", lim, sizeof lim);
    if (has_limit < 0 || (has_limit == 1 && !parse_int_strict(lim, 1, LIST_MAX, limit))) {
        respond_field(res, "limit", "Limite inválido (1–100).");
        return;
    }
    *ok = true;
}

static void respond_quota(ApiResponse *res)
{
    respond_error(res, 429, "quota_exceeded", "Limite da conta atingido.");
}

static void respond_not_found(ApiResponse *res)
{
    respond_error(res, 404, "not_found", "Recurso não encontrado.");
}

static void respond_db(ApiResponse *res, RepoStatus rs)
{
    if (rs == REPO_NOT_FOUND) {
        respond_not_found(res);
    } else {
        respond_error(res, 500, "internal", "Erro interno.");
    }
}

static cJSON *parse_body(const ApiRequest *req, ApiResponse *res)
{
    if (!is_json(req->content_type)) {
        respond_error(res, 415, "unsupported_media_type", "Envie Content-Type: application/json.");
        return NULL;
    }
    cJSON *root = cJSON_ParseWithLength(req->body ? req->body : "", req->body_len);
    if (!cJSON_IsObject(root)) {
        cJSON_Delete(root);
        respond_error(res, 400, "invalid_json", "JSON inválido.");
        return NULL;
    }
    return root;
}

/* --- BirthParsed <-> ChartRecord -------------------------------------------- */

static void record_from_birth(const BirthParsed *b, const TzResolution *r, const char *name, ChartRecord *rec)
{
    const TzInput *t = &b->tz;
    snprintf(rec->name, sizeof rec->name, "%s", name);
    snprintf(rec->birth_local, sizeof rec->birth_local, "%04d-%02d-%02dT%02d:%02d:%02d", t->year, t->month,
             t->day, t->hour, t->minute, t->second);
    rec->city_id = b->city_id;
    snprintf(rec->place_name, sizeof rec->place_name, "%s", b->place_name);
    rec->latitude = b->chart.latitude;
    rec->longitude = b->chart.longitude;
    snprintf(rec->tz_id, sizeof rec->tz_id, "%s", b->tz_id);
    snprintf(rec->time_mode, sizeof rec->time_mode, "%s", tz_mode_id(t->mode));
    rec->fold_choice = t->fold;
    rec->has_manual_offset = t->mode == TZ_MODE_MANUAL;
    rec->manual_offset_sec = t->manual_offset_sec;
    snprintf(rec->node_type, sizeof rec->node_type, "%s", b->chart.node_type == NODE_MEAN ? "mean" : "true");
    cJSON *parts = cJSON_CreateArray();
    for (int i = 0; i < PART_COUNT; i++) {
        if (b->chart.optional_parts & PART_BIT(i)) {
            cJSON_AddItemToArray(parts, cJSON_CreateString(chart_part_id(i)));
        }
    }
    char *p = cJSON_PrintUnformatted(parts);
    snprintf(rec->parts_json, sizeof rec->parts_json, "%s", p ? p : "[]");
    cJSON_free(p);
    cJSON_Delete(parts);
    rec->moieties_json[0] = '\0';
    if (b->chart.custom_moieties) {
        cJSON *m = cJSON_CreateObject();
        for (int i = 0; i < PLANET_COUNT; i++) {
            cJSON_AddNumberToObject(m, chart_planet_id(i), b->chart.moieties[i]);
        }
        char *s = cJSON_PrintUnformatted(m);
        snprintf(rec->moieties_json, sizeof rec->moieties_json, "%s", s ? s : "");
        cJSON_free(s);
        cJSON_Delete(m);
    }
    rec->utc_offset_sec = r->result.offset_sec;
    snprintf(rec->offset_source, sizeof rec->offset_source, "%s", source_id(r->result.source));
    rec->is_dst = r->result.is_dst;
    snprintf(rec->tzdata_version, sizeof rec->tzdata_version, "%s", tz_data_version());
}

/* Reconstrói a entrada a partir do que foi salvo (sempre válido: veio do
   próprio servidor e passou pelos CHECKs do banco). */
static bool birth_from_record(const ChartRecord *rec, BirthParsed *b)
{
    memset(b, 0, sizeof *b);
    TzInput *t = &b->tz;
    if (sscanf(rec->birth_local, "%4d-%2d-%2dT%2d:%2d:%2d", &t->year, &t->month, &t->day, &t->hour,
               &t->minute, &t->second) != 6) {
        return false;
    }
    snprintf(b->tz_id, sizeof b->tz_id, "%s", rec->tz_id);
    snprintf(b->place_name, sizeof b->place_name, "%s", rec->place_name);
    b->city_id = rec->city_id;
    t->longitude = rec->longitude;
    t->fold = rec->fold_choice;
    t->manual_offset_sec = rec->manual_offset_sec;
    if (!mode_from(rec->time_mode, &t->mode)) {
        return false;
    }
    b->chart.latitude = rec->latitude;
    b->chart.longitude = rec->longitude;
    b->chart.node_type = strcmp(rec->node_type, "mean") == 0 ? NODE_MEAN : NODE_TRUE;
    cJSON *parts = cJSON_Parse(rec->parts_json);
    const cJSON *p;
    cJSON_ArrayForEach(p, parts)
    {
        int id = cJSON_IsString(p) ? chart_part_from_id(p->valuestring, strlen(p->valuestring)) : -1;
        if (id >= 0) {
            b->chart.optional_parts |= PART_BIT(id);
        }
    }
    cJSON_Delete(parts);
    if (rec->moieties_json[0]) {
        cJSON *m = cJSON_Parse(rec->moieties_json);
        b->chart.custom_moieties = m != NULL;
        for (int i = 0; m && i < PLANET_COUNT; i++) {
            const cJSON *v = cJSON_GetObjectItemCaseSensitive(m, chart_planet_id(i));
            b->chart.moieties[i] = cJSON_IsNumber(v) ? v->valuedouble : 0;
        }
        cJSON_Delete(m);
    }
    b->tz.tz_id = b->tz_id[0] ? b->tz_id : NULL;
    return true;
}

static cJSON *birth_json(const ChartRecord *rec)
{
    cJSON *j = cJSON_CreateObject();
    char date[11], time[9];
    snprintf(date, sizeof date, "%.10s", rec->birth_local);
    snprintf(time, sizeof time, "%.8s", rec->birth_local + 11);
    cJSON_AddStringToObject(j, "date", date);
    cJSON_AddStringToObject(j, "time", time);
    cJSON *place = cJSON_AddObjectToObject(j, "place");
    if (rec->city_id > 0) {
        cJSON_AddNumberToObject(place, "city_id", (double)rec->city_id);
    } else {
        cJSON_AddNullToObject(place, "city_id");
    }
    cJSON_AddStringToObject(place, "name", rec->place_name);
    cJSON_AddNumberToObject(place, "latitude", rec->latitude);
    cJSON_AddNumberToObject(place, "longitude", rec->longitude);
    cJSON_AddStringToObject(place, "tz_id", rec->tz_id);
    cJSON *tz = cJSON_AddObjectToObject(j, "time_zone");
    cJSON_AddStringToObject(tz, "mode", rec->time_mode);
    if (rec->fold_choice >= 0) {
        cJSON_AddNumberToObject(tz, "fold", rec->fold_choice);
    } else {
        cJSON_AddNullToObject(tz, "fold");
    }
    if (rec->has_manual_offset) {
        cJSON_AddNumberToObject(tz, "manual_offset_sec", rec->manual_offset_sec);
    } else {
        cJSON_AddNullToObject(tz, "manual_offset_sec");
    }
    cJSON *opts = cJSON_AddObjectToObject(j, "options");
    cJSON_AddStringToObject(opts, "node_type", rec->node_type);
    cJSON *parts = cJSON_Parse(rec->parts_json);
    cJSON_AddItemToObject(opts, "parts", parts ? parts : cJSON_CreateArray());
    cJSON *moi = rec->moieties_json[0] ? cJSON_Parse(rec->moieties_json) : NULL;
    cJSON_AddItemToObject(opts, "moieties", moi ? moi : cJSON_CreateNull());
    return j;
}

/* Offset salvo do mapa (StoredChart e exportação). */
static void add_saved_time(cJSON *parent, const ChartRecord *rec)
{
    cJSON *st = cJSON_AddObjectToObject(parent, "saved_time");
    cJSON_AddNumberToObject(st, "utc_offset_sec", rec->utc_offset_sec);
    cJSON_AddStringToObject(st, "offset_source", rec->offset_source);
    cJSON_AddBoolToObject(st, "is_dst", rec->is_dst);
    cJSON_AddStringToObject(st, "tzdata_version", rec->tzdata_version);
}

/* Envelope do StoredChart, com o mapa já calculado (assume chart e warnings). */
static cJSON *stored_envelope(const ChartRecord *rec, const BirthParsed *b, const TzResolution *time,
                              cJSON *chart, cJSON *warnings)
{
    cJSON *j = cJSON_CreateObject();
    cJSON_AddStringToObject(j, "id", rec->public_id);
    cJSON_AddStringToObject(j, "name", rec->name);
    cJSON_AddItemToObject(j, "birth", birth_json(rec));
    add_saved_time(j, rec);
    cJSON_AddItemToObject(j, "time", time_json(&b->tz, time));
    cJSON_AddItemToObject(j, "chart", chart);
    cJSON_AddItemToObject(j, "warnings", warnings ? warnings : cJSON_CreateArray());
    cJSON_AddStringToObject(j, "created_at", rec->created_at);
    cJSON_AddStringToObject(j, "updated_at", rec->updated_at);
    return j;
}

/* Abre um mapa salvo: recalcula com o offset salvo. Se a tzdata atual dá o
   mesmo offset, usa a resolução dela (abreviação, opções, desfecho); senão,
   o offset salvo, com o aviso tz_offset_changed quando a fonte é a tzdata. */
static cJSON *stored_chart_json(Api *api, const ChartRecord *rec, ApiResponse *res)
{
    BirthParsed b;
    if (!birth_from_record(rec, &b)) {
        respond_error(res, 500, "internal", "Erro interno.");
        return NULL;
    }
    TzResolution time = {.outcome = TZ_RESOLVED, .has_result = true};
    time.result.utc_unix = tz_local_seconds(&b.tz) - rec->utc_offset_sec;
    time.result.offset_sec = rec->utc_offset_sec;
    time.result.is_dst = rec->is_dst;
    if (!source_from(rec->offset_source, &time.result.source)) {
        respond_error(res, 500, "internal", "Erro interno.");
        return NULL;
    }
    cJSON *warnings = cJSON_CreateArray();
    TzResolution now;
    if (tz_resolve(&api->tz, &b.tz, &now) == TZ_OK && now.has_result) {
        if (now.result.offset_sec == rec->utc_offset_sec) {
            time = now;
        } else if (time.result.source == TZ_SOURCE_TZDATA) {
            cJSON *w = cJSON_CreateObject();
            cJSON_AddStringToObject(w, "code", "tz_offset_changed");
            cJSON_AddNumberToObject(w, "recalculated_offset_sec", now.result.offset_sec);
            cJSON_AddItemToArray(warnings, w);
        }
    }
    cJSON *chart = compute_chart_json(api, &b.chart, time.result.utc_unix, "birth.date", res);
    if (chart == NULL) {
        cJSON_Delete(warnings);
        return NULL;
    }
    return stored_envelope(rec, &b, &time, chart, warnings);
}

/* --- mapas ---------------------------------------------------------------- */

/* Lê {"name", "birth"}, resolve o fuso e calcula o mapa (antes de gravar:
   nada é salvo se o cálculo falhar). false se já respondeu. */
static bool read_chart_body(Api *api, const ApiRequest *req, ApiResponse *res, ChartRecord *rec,
                            BirthParsed *b, TzResolution *r, cJSON **chart)
{
    cJSON *root = parse_body(req, res);
    if (root == NULL) {
        return false;
    }
    const cJSON *name = cJSON_GetObjectItemCaseSensitive(root, "name");
    if (!cJSON_IsString(name) || !text_ok(name->valuestring, 1, NAME_MAX_CHARS)) {
        cJSON_Delete(root);
        respond_field(res, "name", "O nome precisa ter de 1 a 200 caracteres.");
        return false;
    }
    const char *why;
    const char *field = parse_birth(cJSON_GetObjectItemCaseSensitive(root, "birth"), b, &why);
    if (field) {
        char path[80];
        snprintf(path, sizeof path, "birth%s%s", strcmp(field, "body") == 0 ? "" : ".",
                 strcmp(field, "body") == 0 ? "" : field);
        cJSON_Delete(root);
        respond_field(res, path, why);
        return false;
    }
    if (!resolve_birth(api, b, r, res)) {
        cJSON_Delete(root);
        return false;
    }
    record_from_birth(b, r, name->valuestring, rec);
    cJSON_Delete(root);
    *chart = compute_chart_json(api, &b->chart, r->result.utc_unix, "birth.date", res);
    return *chart != NULL;
}

/* Grava (criação com cota, ou atualização) e responde o StoredChart. */
static void save_chart(Api *api, sqlite3 *db, const Session *s, const ApiRequest *req, ApiResponse *res,
                       const char *id)
{
    ChartRecord *rec = calloc(1, sizeof *rec);
    BirthParsed *b = calloc(1, sizeof *b);
    TzResolution r;
    cJSON *chart = NULL;
    if (rec == NULL || b == NULL) {
        respond_error(res, 500, "internal", "Erro interno.");
    } else if (read_chart_body(api, req, res, rec, b, &r, &chart)) {
        /* Contagem e INSERT na mesma transação: a cota vale sob concorrência. */
        int count = 0;
        RepoStatus rs = db_begin(db) ? REPO_OK : REPO_ERR_DB;
        if (rs == REPO_OK && id == NULL) {
            rs = chart_count(db, s->user_id, &count);
            if (rs == REPO_OK) {
                rs = count >= CHART_QUOTA ? REPO_CONFLICT : chart_insert(db, s->user_id, rec);
            }
        } else if (rs == REPO_OK) {
            snprintf(rec->public_id, sizeof rec->public_id, "%s", id);
            rs = chart_update(db, s->user_id, rec);
        }
        if (rs == REPO_OK && !db_commit(db)) {
            rs = REPO_ERR_DB;
        }
        if (rs != REPO_OK) {
            db_rollback(db);
            cJSON_Delete(chart);
            if (rs == REPO_CONFLICT) {
                respond_quota(res);
            } else {
                respond_db(res, rs);
            }
        } else {
            respond(res, id ? 200 : 201, stored_envelope(rec, b, &r, chart, NULL));
        }
    }
    free(rec);
    free(b);
}

static void chart_show(Api *api, sqlite3 *db, const Session *s, ApiResponse *res, const char *id)
{
    ChartRecord *rec = malloc(sizeof *rec);
    RepoStatus rs = rec ? chart_get(db, s->user_id, id, rec) : REPO_ERR_DB;
    if (rs != REPO_OK) {
        respond_db(res, rs);
    } else {
        cJSON *j = stored_chart_json(api, rec, res);
        if (j) {
            respond(res, 200, j);
        }
    }
    free(rec);
}

typedef struct {
    cJSON *items;
    int limit, count;
    bool more;
    char next[DATA_CURSOR_LEN + 1];
} ListCtx;

static bool chart_item(void *ctx, const ChartRecord *rec)
{
    ListCtx *l = ctx;
    if (l->count == l->limit) { /* há mais: o cursor aponta para o último devolvido */
        l->more = true;
        return false;
    }
    cJSON *j = cJSON_CreateObject();
    cJSON_AddStringToObject(j, "id", rec->public_id);
    cJSON_AddStringToObject(j, "name", rec->name);
    cJSON_AddStringToObject(j, "birth_local", rec->birth_local);
    cJSON_AddStringToObject(j, "place_name", rec->place_name);
    cJSON_AddStringToObject(j, "updated_at", rec->updated_at);
    cJSON_AddItemToArray(l->items, j);
    snprintf(l->next, sizeof l->next, "%s_%s", rec->updated_at, rec->public_id);
    l->count++;
    return true;
}

/* Responde a lista com next_cursor só se havia mais itens. */
static void respond_list(ApiResponse *res, const char *key, ListCtx *l, RepoStatus rs)
{
    if (rs != REPO_OK) {
        cJSON_Delete(l->items);
        respond_db(res, rs);
        return;
    }
    cJSON *out = cJSON_CreateObject();
    cJSON_AddItemToObject(out, key, l->items);
    if (l->more) {
        cJSON_AddStringToObject(out, "next_cursor", l->next);
    } else {
        cJSON_AddNullToObject(out, "next_cursor");
    }
    respond(res, 200, out);
}

static void chart_index(sqlite3 *db, const Session *s, const ApiRequest *req, ApiResponse *res)
{
    char q[NAME_MAX_CHARS * 4 + 1] = "", cursor[DATA_CURSOR_LEN + 2] = "";
    long limit = LIST_DEFAULT;
    bool ok;
    parse_cursor_limit(req, res, cursor, &limit, &ok);
    if (!ok) {
        return;
    }
    int has_q = query_get(req->query, "q", q, sizeof q);
    if (has_q < 0 || (has_q == 1 && !text_ok(q, 0, NAME_MAX_CHARS))) {
        respond_field(res, "q", "Busca inválida.");
        return;
    }
    ListCtx l = {.items = cJSON_CreateArray(), .limit = (int)limit};
    /* Pede um a mais para saber se há próxima página. */
    RepoStatus rs = chart_list(db, s->user_id, q, cursor[0] ? cursor : NULL, (int)limit + 1, chart_item, &l);
    respond_list(res, "charts", &l, rs);
}

static void chart_remove(sqlite3 *db, const Session *s, ApiResponse *res, const char *id)
{
    RepoStatus rs = chart_delete(db, s->user_id, id);
    if (rs != REPO_OK) {
        respond_db(res, rs);
        return;
    }
    respond_empty(res, 204);
}

/* --- notas ------------------------------------------------------------------ */

static cJSON *note_json(const NoteRecord *n)
{
    cJSON *j = cJSON_CreateObject();
    cJSON_AddStringToObject(j, "id", n->public_id);
    if (n->chart_public_id[0]) {
        cJSON_AddStringToObject(j, "chart_id", n->chart_public_id);
    } else {
        cJSON_AddNullToObject(j, "chart_id");
    }
    cJSON_AddStringToObject(j, "title", n->title);
    cJSON_AddStringToObject(j, "body_md", n->body_md ? n->body_md : "");
    cJSON_AddStringToObject(j, "created_at", n->created_at);
    cJSON_AddStringToObject(j, "updated_at", n->updated_at);
    return j;
}

static bool note_item(void *ctx, const NoteRecord *rec)
{
    ListCtx *l = ctx;
    if (l->count == l->limit) {
        l->more = true;
        return false;
    }
    cJSON_AddItemToArray(l->items, note_json(rec));
    snprintf(l->next, sizeof l->next, "%s_%s", rec->updated_at, rec->public_id);
    l->count++;
    return true;
}

/* Lê {"title", "body_md"[, "chart_id"]}. root fica com o chamador. */
static bool read_note_fields(cJSON *root, ApiResponse *res, const char **title, const char **body)
{
    const cJSON *t = cJSON_GetObjectItemCaseSensitive(root, "title");
    const cJSON *b = cJSON_GetObjectItemCaseSensitive(root, "body_md");
    if (!cJSON_IsString(t) || !text_ok(t->valuestring, 0, NAME_MAX_CHARS)) {
        respond_field(res, "title", "O título pode ter até 200 caracteres.");
        return false;
    }
    if (!cJSON_IsString(b) || !body_ok(b->valuestring)) {
        respond_field(res, "body_md", "O texto pode ter até 32 KiB.");
        return false;
    }
    *title = t->valuestring;
    *body = b->valuestring;
    return true;
}

static void note_create(sqlite3 *db, const Session *s, const ApiRequest *req, ApiResponse *res,
                        const char *chart_from_path)
{
    cJSON *root = parse_body(req, res);
    if (root == NULL) {
        return;
    }
    const char *title, *body;
    const char *chart = chart_from_path;
    if (!read_note_fields(root, res, &title, &body)) {
        cJSON_Delete(root);
        return;
    }
    if (chart == NULL) {
        const cJSON *c = cJSON_GetObjectItemCaseSensitive(root, "chart_id");
        if (c && !cJSON_IsNull(c) && (!cJSON_IsString(c) || !db_public_id_is_valid(c->valuestring))) {
            cJSON_Delete(root);
            respond_field(res, "chart_id", "Mapa inválido.");
            return;
        }
        chart = cJSON_IsString(c) ? c->valuestring : "";
    }
    int count = 0;
    NoteRecord n = {0};
    RepoStatus rs = db_begin(db) ? note_count(db, s->user_id, &count) : REPO_ERR_DB;
    if (rs == REPO_OK) {
        rs = count >= NOTE_QUOTA ? REPO_CONFLICT : note_insert(db, s->user_id, chart, title, body, &n);
    }
    if (rs == REPO_OK && !db_commit(db)) {
        rs = REPO_ERR_DB;
    }
    if (rs != REPO_OK) {
        db_rollback(db);
        if (rs == REPO_CONFLICT) {
            respond_quota(res);
        } else {
            respond_db(res, rs);
        }
    } else {
        respond(res, 201, note_json(&n));
    }
    note_record_free(&n);
    cJSON_Delete(root);
}

static void note_replace(sqlite3 *db, const Session *s, const ApiRequest *req, ApiResponse *res, const char *id)
{
    cJSON *root = parse_body(req, res);
    if (root == NULL) {
        return;
    }
    const char *title, *body;
    NoteRecord n = {0};
    if (read_note_fields(root, res, &title, &body)) {
        RepoStatus rs = note_update(db, s->user_id, id, title, body, &n);
        if (rs != REPO_OK) {
            respond_db(res, rs);
        } else {
            respond(res, 200, note_json(&n));
        }
    }
    note_record_free(&n);
    cJSON_Delete(root);
}

static void note_index(sqlite3 *db, const Session *s, const ApiRequest *req, ApiResponse *res, const char *chart)
{
    char cursor[DATA_CURSOR_LEN + 2] = "", general[8];
    long limit = LIST_DEFAULT;
    bool ok;
    parse_cursor_limit(req, res, cursor, &limit, &ok);
    if (!ok) {
        return;
    }
    NoteFilter f = chart ? NOTES_OF_CHART : NOTES_ALL;
    int g = chart ? 0 : query_get(req->query, "general", general, sizeof general);
    if (g < 0 || (g == 1 && strcmp(general, "true") != 0 && strcmp(general, "false") != 0)) {
        respond_field(res, "general", "Use true ou false.");
        return;
    }
    if (g == 1 && strcmp(general, "true") == 0) {
        f = NOTES_GENERAL;
    }
    ListCtx l = {.items = cJSON_CreateArray(), .limit = (int)limit};
    RepoStatus rs = note_list(db, s->user_id, f, chart, cursor[0] ? cursor : NULL, (int)limit + 1, note_item, &l);
    respond_list(res, "notes", &l, rs);
}

static void note_show(sqlite3 *db, const Session *s, ApiResponse *res, const char *id)
{
    NoteRecord n = {0};
    RepoStatus rs = note_get(db, s->user_id, id, &n);
    if (rs != REPO_OK) {
        respond_db(res, rs);
    } else {
        respond(res, 200, note_json(&n));
    }
    note_record_free(&n);
}

static void note_remove(sqlite3 *db, const Session *s, ApiResponse *res, const char *id)
{
    RepoStatus rs = note_delete(db, s->user_id, id);
    if (rs != REPO_OK) {
        respond_db(res, rs);
        return;
    }
    respond_empty(res, 204);
}

/* --- roteamento ------------------------------------------------------------- */

typedef enum { R_NONE, R_CHARTS, R_CHART, R_CHART_NOTES, R_NOTES, R_NOTE } Route;

/* Classifica o caminho; id recebe o id público (se houver). Id malformado
   cai em R_NONE + bad_id (404 sem ir ao banco). */
static Route classify(const char *path, char id[DB_PUBLIC_ID_LEN + 1], bool *bad_id)
{
    *bad_id = false;
    id[0] = '\0';
    if (strcmp(path, "/api/charts") == 0) {
        return R_CHARTS;
    }
    if (strcmp(path, "/api/notes") == 0) {
        return R_NOTES;
    }
    const char *rest;
    bool chart = strncmp(path, "/api/charts/", 12) == 0;
    if (chart) {
        rest = path + 12;
    } else if (strncmp(path, "/api/notes/", 11) == 0) {
        rest = path + 11;
    } else {
        return R_NONE;
    }
    size_t n = strcspn(rest, "/");
    const char *tail = rest + n;
    if (strcmp(tail, "") != 0 && !(chart && strcmp(tail, "/notes") == 0)) {
        return R_NONE;
    }
    if (n != DB_PUBLIC_ID_LEN) {
        *bad_id = true;
        return R_NONE;
    }
    memcpy(id, rest, n);
    id[n] = '\0';
    if (!db_public_id_is_valid(id)) {
        *bad_id = true;
        return R_NONE;
    }
    return !chart ? R_NOTE : tail[0] ? R_CHART_NOTES : R_CHART;
}

bool api_data_route(Api *api, const ApiRequest *req, ApiResponse *res)
{
    char id[DB_PUBLIC_ID_LEN + 1];
    bool bad_id;
    Route r = classify(req->path, id, &bad_id);
    const char *m = req->method;
    bool get = strcmp(m, "GET") == 0 || strcmp(m, "HEAD") == 0;
    bool post = strcmp(m, "POST") == 0, put = strcmp(m, "PUT") == 0, del = strcmp(m, "DELETE") == 0;
    bool allowed = (r == R_CHARTS && (get || post)) || (r == R_CHART && (get || put || del)) ||
                   (r == R_CHART_NOTES && (get || post)) || (r == R_NOTES && (get || post)) ||
                   (r == R_NOTE && (get || put || del));
    if (!allowed && !bad_id) {
        return false; /* 404 do roteador geral */
    }
    sqlite3 *db;
    if (db_pool_take(api->data, &db) != DB_POOL_OK) {
        respond_error(res, 500, "internal", "Erro interno.");
        return true;
    }
    Session s;
    /* Sessão (e CSRF) antes de qualquer coisa: sem login, 401 até para id ruim. */
    if (api_require_session(api, db, req, res, &s)) {
        if (bad_id) {
            respond_not_found(res);
        } else if (r == R_CHARTS) {
            if (get) {
                chart_index(db, &s, req, res);
            } else {
                save_chart(api, db, &s, req, res, NULL);
            }
        } else if (r == R_CHART) {
            if (get) {
                chart_show(api, db, &s, res, id);
            } else if (put) {
                save_chart(api, db, &s, req, res, id);
            } else {
                chart_remove(db, &s, res, id);
            }
        } else if (r == R_CHART_NOTES) {
            if (get) {
                note_index(db, &s, req, res, id);
            } else {
                note_create(db, &s, req, res, id);
            }
        } else if (r == R_NOTES) {
            if (get) {
                note_index(db, &s, req, res, NULL);
            } else {
                note_create(db, &s, req, res, NULL);
            }
        } else if (get) {
            note_show(db, &s, res, id);
        } else if (put) {
            note_replace(db, &s, req, res, id);
        } else {
            note_remove(db, &s, res, id);
        }
    }
    db_pool_give(api->data, db);
    return true;
}

/* --- exportação --------------------------------------------------------------- */

static bool export_chart_item(void *ctx, const ChartRecord *rec)
{
    cJSON *j = cJSON_CreateObject();
    cJSON_AddStringToObject(j, "id", rec->public_id);
    cJSON_AddStringToObject(j, "name", rec->name);
    cJSON_AddItemToObject(j, "birth", birth_json(rec));
    add_saved_time(j, rec);
    cJSON_AddStringToObject(j, "created_at", rec->created_at);
    cJSON_AddStringToObject(j, "updated_at", rec->updated_at);
    cJSON_AddItemToArray(ctx, j);
    return true;
}

typedef struct {
    char *buf;
    size_t len, cap;
    size_t first; /* posição do primeiro item do array (sem vírgula antes) */
    bool ok;
} TextBuf;

static void text_append(TextBuf *t, const char *s, size_t n)
{
    if (!t->ok) {
        return;
    }
    if (t->len + n + 1 > t->cap) {
        size_t cap = t->cap ? t->cap : 4096;
        while (cap < t->len + n + 1) {
            cap *= 2;
        }
        char *p = realloc(t->buf, cap);
        if (p == NULL) {
            t->ok = false;
            return;
        }
        t->buf = p;
        t->cap = cap;
    }
    memcpy(t->buf + t->len, s, n);
    t->len += n;
    t->buf[t->len] = '\0';
}

static bool export_note_item(void *ctx, const NoteRecord *rec)
{
    TextBuf *t = ctx;
    cJSON *j = note_json(rec);
    char *txt = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    if (txt == NULL) {
        t->ok = false;
        return false;
    }
    if (t->len > t->first) {
        text_append(t, ",", 1);
    }
    text_append(t, txt, strlen(txt));
    cJSON_free(txt);
    return t->ok;
}

/* Limite -1: todas as linhas (LIMIT -1 no SQLite); a exportação não corta. */
cJSON *export_charts_json(sqlite3 *db, int64_t user_id)
{
    cJSON *arr = cJSON_CreateArray();
    if (chart_list(db, user_id, NULL, NULL, -1, export_chart_item, arr) != REPO_OK) {
        cJSON_Delete(arr);
        return NULL;
    }
    return arr;
}

char *export_body(sqlite3 *db, int64_t user_id, const char *head)
{
    size_t hlen = strlen(head);
    if (hlen < 2 || head[hlen - 1] != '}') {
        return NULL;
    }
    TextBuf t = {.ok = true};
    text_append(&t, head, hlen - 1);
    text_append(&t, hlen > 2 ? ",\"notes\":[" : "\"notes\":[", hlen > 2 ? 10 : 9);
    t.first = t.len;
    if (note_list(db, user_id, NOTES_ALL, NULL, NULL, -1, export_note_item, &t) != REPO_OK) {
        t.ok = false;
    }
    text_append(&t, "]}", 2);
    if (!t.ok) {
        free(t.buf);
        return NULL;
    }
    return t.buf;
}
