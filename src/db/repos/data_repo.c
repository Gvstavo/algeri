#define _POSIX_C_SOURCE 200809L /* strdup */

#include "data_repo.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool prepare(sqlite3 *db, const char *sql, sqlite3_stmt **st)
{
    if (sqlite3_prepare_v2(db, sql, -1, st, NULL) != SQLITE_OK) {
        fprintf(stderr, "data_repo: %s\n", sqlite3_errmsg(db));
        return false;
    }
    return true;
}

static void copy_text(sqlite3_stmt *st, int col, char *out, size_t len)
{
    const char *v = (const char *)sqlite3_column_text(st, col);
    snprintf(out, len, "%s", v ? v : "");
}

/* Passo final de INSERT/UPDATE/DELETE; changes == 0 vira NOT_FOUND. */
static RepoStatus finish(sqlite3_stmt *st, bool need_change)
{
    sqlite3 *db = sqlite3_db_handle(st);
    int rc = sqlite3_step(st);
    int ext = sqlite3_extended_errcode(db);
    sqlite3_finalize(st);
    if (rc != SQLITE_DONE) {
        if (ext == SQLITE_CONSTRAINT_UNIQUE || ext == SQLITE_CONSTRAINT_PRIMARYKEY) {
            return REPO_CONFLICT;
        }
        fprintf(stderr, "data_repo: %s\n", sqlite3_errstr(ext));
        return REPO_ERR_DB;
    }
    return need_change && sqlite3_changes(db) == 0 ? REPO_NOT_FOUND : REPO_OK;
}

static RepoStatus count_rows(sqlite3 *db, const char *sql, int64_t user_id, int *count)
{
    sqlite3_stmt *st;
    *count = 0;
    if (!prepare(db, sql, &st)) {
        return REPO_ERR_DB;
    }
    sqlite3_bind_int64(st, 1, user_id);
    RepoStatus rs = REPO_ERR_DB;
    if (sqlite3_step(st) == SQLITE_ROW) {
        *count = sqlite3_column_int(st, 0);
        rs = REPO_OK;
    }
    sqlite3_finalize(st);
    return rs;
}

bool data_cursor_is_valid(const char *c)
{
    static const char pat[] = "dddd-dd-ddTdd:dd:ddZ_";
    if (c == NULL || strlen(c) != DATA_CURSOR_LEN) {
        return false;
    }
    for (size_t i = 0; i < sizeof pat - 1; i++) {
        if (pat[i] == 'd' ? (c[i] < '0' || c[i] > '9') : c[i] != pat[i]) {
            return false;
        }
    }
    return db_public_id_is_valid(c + sizeof pat - 1);
}

/* Liga o cursor nos parâmetros ia (updated_at) e ib (public_id). */
static void bind_cursor(sqlite3_stmt *st, int ia, int ib, const char *cursor)
{
    sqlite3_bind_text(st, ia, cursor, DB_TIME_LEN - 1, SQLITE_STATIC);
    sqlite3_bind_text(st, ib, cursor + DB_TIME_LEN, DB_PUBLIC_ID_LEN, SQLITE_STATIC);
}

/* --- mapas ---------------------------------------------------------------- */

#define CHART_COLS                                                                                 \
    "public_id, name, birth_local, city_id, place_name, latitude, longitude, tz_id, time_mode,"   \
    " fold_choice, manual_offset_sec, node_type, parts, moieties, utc_offset_sec, offset_source," \
    " is_dst, tzdata_version, created_at, updated_at"

static void read_chart(sqlite3_stmt *st, ChartRecord *r)
{
    copy_text(st, 0, r->public_id, sizeof r->public_id);
    copy_text(st, 1, r->name, sizeof r->name);
    copy_text(st, 2, r->birth_local, sizeof r->birth_local);
    r->city_id = sqlite3_column_int64(st, 3);
    copy_text(st, 4, r->place_name, sizeof r->place_name);
    r->latitude = sqlite3_column_double(st, 5);
    r->longitude = sqlite3_column_double(st, 6);
    copy_text(st, 7, r->tz_id, sizeof r->tz_id);
    copy_text(st, 8, r->time_mode, sizeof r->time_mode);
    r->fold_choice = sqlite3_column_type(st, 9) == SQLITE_NULL ? -1 : sqlite3_column_int(st, 9);
    r->has_manual_offset = sqlite3_column_type(st, 10) != SQLITE_NULL;
    r->manual_offset_sec = sqlite3_column_int(st, 10);
    copy_text(st, 11, r->node_type, sizeof r->node_type);
    copy_text(st, 12, r->parts_json, sizeof r->parts_json);
    copy_text(st, 13, r->moieties_json, sizeof r->moieties_json);
    r->utc_offset_sec = sqlite3_column_int(st, 14);
    copy_text(st, 15, r->offset_source, sizeof r->offset_source);
    r->is_dst = sqlite3_column_int(st, 16) != 0;
    copy_text(st, 17, r->tzdata_version, sizeof r->tzdata_version);
    copy_text(st, 18, r->created_at, sizeof r->created_at);
    copy_text(st, 19, r->updated_at, sizeof r->updated_at);
}

/* Liga os campos de entrada do mapa nos parâmetros 1..17. */
static void bind_chart(sqlite3_stmt *st, const ChartRecord *r)
{
    sqlite3_bind_text(st, 1, r->name, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 2, r->birth_local, -1, SQLITE_STATIC);
    if (r->city_id > 0) {
        sqlite3_bind_int64(st, 3, r->city_id);
    } else {
        sqlite3_bind_null(st, 3);
    }
    sqlite3_bind_text(st, 4, r->place_name, -1, SQLITE_STATIC);
    sqlite3_bind_double(st, 5, r->latitude);
    sqlite3_bind_double(st, 6, r->longitude);
    sqlite3_bind_text(st, 7, r->tz_id, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 8, r->time_mode, -1, SQLITE_STATIC);
    if (r->fold_choice >= 0) {
        sqlite3_bind_int(st, 9, r->fold_choice);
    } else {
        sqlite3_bind_null(st, 9);
    }
    if (r->has_manual_offset) {
        sqlite3_bind_int(st, 10, r->manual_offset_sec);
    } else {
        sqlite3_bind_null(st, 10);
    }
    sqlite3_bind_text(st, 11, r->node_type, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 12, r->parts_json[0] ? r->parts_json : "[]", -1, SQLITE_STATIC);
    if (r->moieties_json[0]) {
        sqlite3_bind_text(st, 13, r->moieties_json, -1, SQLITE_STATIC);
    } else {
        sqlite3_bind_null(st, 13);
    }
    sqlite3_bind_int(st, 14, r->utc_offset_sec);
    sqlite3_bind_text(st, 15, r->offset_source, -1, SQLITE_STATIC);
    sqlite3_bind_int(st, 16, r->is_dst);
    sqlite3_bind_text(st, 17, r->tzdata_version, -1, SQLITE_STATIC);
}

RepoStatus chart_count(sqlite3 *db, int64_t user_id, int *count)
{
    return count_rows(db, "SELECT count(*) FROM charts WHERE user_id = ?", user_id, count);
}

RepoStatus chart_insert(sqlite3 *db, int64_t user_id, ChartRecord *rec)
{
    sqlite3_stmt *st;
    db_new_public_id(rec->public_id);
    db_now(rec->created_at);
    memcpy(rec->updated_at, rec->created_at, sizeof rec->updated_at);
    if (!prepare(db,
                 "INSERT INTO charts (name, birth_local, city_id, place_name, latitude, longitude, tz_id,"
                 " time_mode, fold_choice, manual_offset_sec, node_type, parts, moieties, utc_offset_sec,"
                 " offset_source, is_dst, tzdata_version, public_id, user_id, created_at, updated_at)"
                 " VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12, ?13, ?14, ?15, ?16, ?17,"
                 " ?18, ?19, ?20, ?20)",
                 &st)) {
        return REPO_ERR_DB;
    }
    bind_chart(st, rec);
    sqlite3_bind_text(st, 18, rec->public_id, -1, SQLITE_STATIC);
    sqlite3_bind_int64(st, 19, user_id);
    sqlite3_bind_text(st, 20, rec->created_at, -1, SQLITE_STATIC);
    return finish(st, false);
}

RepoStatus chart_update(sqlite3 *db, int64_t user_id, ChartRecord *rec)
{
    sqlite3_stmt *st;
    db_now(rec->updated_at);
    if (!prepare(db,
                 "UPDATE charts SET name = ?1, birth_local = ?2, city_id = ?3, place_name = ?4,"
                 " latitude = ?5, longitude = ?6, tz_id = ?7, time_mode = ?8, fold_choice = ?9,"
                 " manual_offset_sec = ?10, node_type = ?11, parts = ?12, moieties = ?13,"
                 " utc_offset_sec = ?14, offset_source = ?15, is_dst = ?16, tzdata_version = ?17,"
                 " updated_at = ?20 WHERE public_id = ?18 AND user_id = ?19",
                 &st)) {
        return REPO_ERR_DB;
    }
    bind_chart(st, rec);
    sqlite3_bind_text(st, 18, rec->public_id, -1, SQLITE_STATIC);
    sqlite3_bind_int64(st, 19, user_id);
    sqlite3_bind_text(st, 20, rec->updated_at, -1, SQLITE_STATIC);
    RepoStatus rs = finish(st, true);
    return rs == REPO_OK ? chart_get(db, user_id, rec->public_id, rec) : rs;
}

RepoStatus chart_get(sqlite3 *db, int64_t user_id, const char *public_id, ChartRecord *out)
{
    sqlite3_stmt *st;
    if (!prepare(db, "SELECT " CHART_COLS " FROM charts WHERE public_id = ? AND user_id = ?", &st)) {
        return REPO_ERR_DB;
    }
    sqlite3_bind_text(st, 1, public_id, -1, SQLITE_STATIC);
    sqlite3_bind_int64(st, 2, user_id);
    int rc = sqlite3_step(st);
    if (rc == SQLITE_ROW) {
        read_chart(st, out);
    }
    sqlite3_finalize(st);
    return rc == SQLITE_ROW ? REPO_OK : rc == SQLITE_DONE ? REPO_NOT_FOUND : REPO_ERR_DB;
}

RepoStatus chart_delete(sqlite3 *db, int64_t user_id, const char *public_id)
{
    sqlite3_stmt *st;
    if (!prepare(db, "DELETE FROM charts WHERE public_id = ? AND user_id = ?", &st)) {
        return REPO_ERR_DB;
    }
    sqlite3_bind_text(st, 1, public_id, -1, SQLITE_STATIC);
    sqlite3_bind_int64(st, 2, user_id);
    return finish(st, true);
}

RepoStatus chart_list(sqlite3 *db, int64_t user_id, const char *q, const char *cursor, int limit,
                      ChartListFn cb, void *ctx)
{
    sqlite3_stmt *st;
    if (!prepare(db,
                 "SELECT " CHART_COLS " FROM charts WHERE user_id = ?1"
                 " AND (?2 IS NULL OR name LIKE '%' || replace(replace(replace(?2, '\\', '\\\\'), '%', '\\%'),"
                 " '_', '\\_') || '%' ESCAPE '\\')"
                 " AND (?3 IS NULL OR (updated_at, public_id) < (?3, ?4))"
                 " ORDER BY updated_at DESC, public_id DESC LIMIT ?5",
                 &st)) {
        return REPO_ERR_DB;
    }
    sqlite3_bind_int64(st, 1, user_id);
    if (q && q[0]) {
        sqlite3_bind_text(st, 2, q, -1, SQLITE_STATIC);
    }
    if (cursor) {
        bind_cursor(st, 3, 4, cursor);
    }
    sqlite3_bind_int(st, 5, limit);
    ChartRecord *rec = malloc(sizeof *rec);
    int rc = SQLITE_NOMEM;
    while (rec && (rc = sqlite3_step(st)) == SQLITE_ROW) {
        read_chart(st, rec);
        if (!cb(ctx, rec)) {
            rc = SQLITE_DONE;
            break;
        }
    }
    free(rec);
    sqlite3_finalize(st);
    return rc == SQLITE_DONE ? REPO_OK : REPO_ERR_DB;
}

/* --- notas ----------------------------------------------------------------- */

#define NOTE_SELECT                                                                              \
    "SELECT n.public_id, coalesce(c.public_id, ''), n.title, n.body_md, n.created_at, n.updated_at" \
    " FROM notes n LEFT JOIN charts c ON c.id = n.chart_id"

static bool read_note(sqlite3_stmt *st, NoteRecord *r)
{
    copy_text(st, 0, r->public_id, sizeof r->public_id);
    copy_text(st, 1, r->chart_public_id, sizeof r->chart_public_id);
    copy_text(st, 2, r->title, sizeof r->title);
    const char *body = (const char *)sqlite3_column_text(st, 3);
    free(r->body_md);
    r->body_md = strdup(body ? body : "");
    copy_text(st, 4, r->created_at, sizeof r->created_at);
    copy_text(st, 5, r->updated_at, sizeof r->updated_at);
    return r->body_md != NULL;
}

void note_record_free(NoteRecord *rec)
{
    if (rec) {
        free(rec->body_md);
        rec->body_md = NULL;
    }
}

/* Id interno do mapa do usuário (NOT_FOUND se não existe ou é de outro). */
static RepoStatus chart_internal_id(sqlite3 *db, int64_t user_id, const char *public_id, int64_t *id)
{
    sqlite3_stmt *st;
    if (!prepare(db, "SELECT id FROM charts WHERE public_id = ? AND user_id = ?", &st)) {
        return REPO_ERR_DB;
    }
    sqlite3_bind_text(st, 1, public_id, -1, SQLITE_STATIC);
    sqlite3_bind_int64(st, 2, user_id);
    int rc = sqlite3_step(st);
    if (rc == SQLITE_ROW) {
        *id = sqlite3_column_int64(st, 0);
    }
    sqlite3_finalize(st);
    return rc == SQLITE_ROW ? REPO_OK : rc == SQLITE_DONE ? REPO_NOT_FOUND : REPO_ERR_DB;
}

RepoStatus note_count(sqlite3 *db, int64_t user_id, int *count)
{
    return count_rows(db, "SELECT count(*) FROM notes WHERE user_id = ?", user_id, count);
}

RepoStatus note_insert(sqlite3 *db, int64_t user_id, const char *chart_public_id, const char *title,
                       const char *body_md, NoteRecord *out)
{
    int64_t chart_id = 0;
    if (chart_public_id && chart_public_id[0]) {
        RepoStatus rs = chart_internal_id(db, user_id, chart_public_id, &chart_id);
        if (rs != REPO_OK) {
            return rs;
        }
    }
    sqlite3_stmt *st;
    char pid[DB_PUBLIC_ID_LEN + 1], now[DB_TIME_LEN];
    db_new_public_id(pid);
    db_now(now);
    if (!prepare(db,
                 "INSERT INTO notes (public_id, user_id, chart_id, title, body_md, created_at, updated_at)"
                 " VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?6)",
                 &st)) {
        return REPO_ERR_DB;
    }
    sqlite3_bind_text(st, 1, pid, -1, SQLITE_STATIC);
    sqlite3_bind_int64(st, 2, user_id);
    if (chart_id) {
        sqlite3_bind_int64(st, 3, chart_id);
    } else {
        sqlite3_bind_null(st, 3);
    }
    sqlite3_bind_text(st, 4, title, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 5, body_md, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 6, now, -1, SQLITE_STATIC);
    RepoStatus rs = finish(st, false);
    return rs == REPO_OK ? note_get(db, user_id, pid, out) : rs;
}

RepoStatus note_update(sqlite3 *db, int64_t user_id, const char *public_id, const char *title,
                       const char *body_md, NoteRecord *out)
{
    sqlite3_stmt *st;
    char now[DB_TIME_LEN];
    db_now(now);
    if (!prepare(db, "UPDATE notes SET title = ?, body_md = ?, updated_at = ? WHERE public_id = ? AND user_id = ?",
                 &st)) {
        return REPO_ERR_DB;
    }
    sqlite3_bind_text(st, 1, title, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 2, body_md, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 3, now, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 4, public_id, -1, SQLITE_STATIC);
    sqlite3_bind_int64(st, 5, user_id);
    RepoStatus rs = finish(st, true);
    return rs == REPO_OK ? note_get(db, user_id, public_id, out) : rs;
}

RepoStatus note_get(sqlite3 *db, int64_t user_id, const char *public_id, NoteRecord *out)
{
    sqlite3_stmt *st;
    if (!prepare(db, NOTE_SELECT " WHERE n.public_id = ? AND n.user_id = ?", &st)) {
        return REPO_ERR_DB;
    }
    sqlite3_bind_text(st, 1, public_id, -1, SQLITE_STATIC);
    sqlite3_bind_int64(st, 2, user_id);
    int rc = sqlite3_step(st);
    bool ok = rc == SQLITE_ROW && read_note(st, out);
    sqlite3_finalize(st);
    return ok ? REPO_OK : rc == SQLITE_DONE ? REPO_NOT_FOUND : REPO_ERR_DB;
}

RepoStatus note_delete(sqlite3 *db, int64_t user_id, const char *public_id)
{
    sqlite3_stmt *st;
    if (!prepare(db, "DELETE FROM notes WHERE public_id = ? AND user_id = ?", &st)) {
        return REPO_ERR_DB;
    }
    sqlite3_bind_text(st, 1, public_id, -1, SQLITE_STATIC);
    sqlite3_bind_int64(st, 2, user_id);
    return finish(st, true);
}

RepoStatus note_list(sqlite3 *db, int64_t user_id, NoteFilter filter, const char *chart_public_id,
                     const char *cursor, int limit, NoteListFn cb, void *ctx)
{
    int64_t chart_id = 0;
    if (filter == NOTES_OF_CHART) {
        RepoStatus rs = chart_internal_id(db, user_id, chart_public_id, &chart_id);
        if (rs != REPO_OK) {
            return rs;
        }
    }
    /* Um SQL por filtro, para o planejador usar o índice de chart_id na
       listagem de um mapa. ?3 só aparece no filtro por mapa. */
#define NOTE_PAGE " AND (?4 IS NULL OR (n.updated_at, n.public_id) < (?4, ?5))" \
                  " ORDER BY n.updated_at DESC, n.public_id DESC LIMIT ?6"
    static const char *const sql[] = {
        NOTE_SELECT " WHERE n.user_id = ?1" NOTE_PAGE,
        NOTE_SELECT " WHERE n.user_id = ?1 AND n.chart_id IS NULL" NOTE_PAGE,
        NOTE_SELECT " WHERE n.user_id = ?1 AND n.chart_id = ?3" NOTE_PAGE,
    };
#undef NOTE_PAGE
    sqlite3_stmt *st;
    if (!prepare(db, sql[filter == NOTES_ALL ? 0 : filter == NOTES_GENERAL ? 1 : 2], &st)) {
        return REPO_ERR_DB;
    }
    sqlite3_bind_int64(st, 1, user_id);
    sqlite3_bind_int64(st, 3, chart_id);
    if (cursor) {
        bind_cursor(st, 4, 5, cursor);
    }
    sqlite3_bind_int(st, 6, limit);
    NoteRecord rec = {0};
    int rc;
    while ((rc = sqlite3_step(st)) == SQLITE_ROW) {
        if (!read_note(st, &rec)) {
            rc = SQLITE_NOMEM;
            break;
        }
        if (!cb(ctx, &rec)) {
            rc = SQLITE_DONE;
            break;
        }
    }
    note_record_free(&rec);
    sqlite3_finalize(st);
    return rc == SQLITE_DONE ? REPO_OK : REPO_ERR_DB;
}
