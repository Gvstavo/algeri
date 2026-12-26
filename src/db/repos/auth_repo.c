#include "auth_repo.h"

#include <stdio.h>
#include <string.h>

#include <sodium.h>

static void copy_text(sqlite3_stmt *st, int col, char *out, size_t len)
{
    const char *v = (const char *)sqlite3_column_text(st, col);
    snprintf(out, len, "%s", v ? v : "");
}

/* Executa um statement sem linhas de resultado. Só UNIQUE/PK viram
   REPO_CONFLICT; CHECK, NOT NULL e FK são erro (com log). */
static RepoStatus run(sqlite3_stmt *st)
{
    sqlite3 *db = sqlite3_db_handle(st);
    int rc = sqlite3_step(st);
    int ext = sqlite3_extended_errcode(db);
    sqlite3_finalize(st);
    if (rc == SQLITE_DONE) {
        return REPO_OK;
    }
    if (ext == SQLITE_CONSTRAINT_UNIQUE || ext == SQLITE_CONSTRAINT_PRIMARYKEY) {
        return REPO_CONFLICT;
    }
    fprintf(stderr, "auth_repo: %s\n", sqlite3_errstr(ext));
    return REPO_ERR_DB;
}

static bool prepare(sqlite3 *db, const char *sql, sqlite3_stmt **st)
{
    if (sqlite3_prepare_v2(db, sql, -1, st, NULL) != SQLITE_OK) {
        fprintf(stderr, "auth_repo: %s\n", sqlite3_errmsg(db));
        return false;
    }
    return true;
}

#define USER_COLS "id, public_id, email, password_hash, display_name, created_at"

static RepoStatus read_user(sqlite3_stmt *st, User *out)
{
    int rc = sqlite3_step(st);
    if (rc == SQLITE_ROW) {
        out->id = sqlite3_column_int64(st, 0);
        copy_text(st, 1, out->public_id, sizeof out->public_id);
        copy_text(st, 2, out->email, sizeof out->email);
        copy_text(st, 3, out->password_hash, sizeof out->password_hash);
        copy_text(st, 4, out->display_name, sizeof out->display_name);
        copy_text(st, 5, out->created_at, sizeof out->created_at);
    }
    sqlite3_finalize(st);
    return rc == SQLITE_ROW ? REPO_OK : rc == SQLITE_DONE ? REPO_NOT_FOUND : REPO_ERR_DB;
}

RepoStatus user_create(sqlite3 *db, const char *email, const char *password_hash,
                       const char *display_name, User *out)
{
    sqlite3_stmt *st;
    char now[DB_TIME_LEN];
    char pid[DB_PUBLIC_ID_LEN + 1];
    db_now(now);
    db_new_public_id(pid);
    if (!prepare(db,
                 "INSERT INTO users (public_id, email, password_hash, display_name, created_at, updated_at)"
                 " VALUES (?, ?, ?, ?, ?, ?)",
                 &st)) {
        return REPO_ERR_DB;
    }
    sqlite3_bind_text(st, 1, pid, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 2, email, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 3, password_hash, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 4, display_name, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 5, now, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 6, now, -1, SQLITE_STATIC);
    RepoStatus rs = run(st);
    if (rs != REPO_OK) {
        return rs;
    }
    int64_t id = sqlite3_last_insert_rowid(db);
    if (!prepare(db, "INSERT INTO user_settings (user_id) VALUES (?)", &st)) {
        return REPO_ERR_DB;
    }
    sqlite3_bind_int64(st, 1, id);
    rs = run(st);
    return rs == REPO_OK ? user_find_by_id(db, id, out) : REPO_ERR_DB;
}

RepoStatus user_find_by_email(sqlite3 *db, const char *email, User *out)
{
    sqlite3_stmt *st;
    if (!prepare(db, "SELECT " USER_COLS " FROM users WHERE email = ?", &st)) {
        return REPO_ERR_DB;
    }
    sqlite3_bind_text(st, 1, email, -1, SQLITE_STATIC);
    return read_user(st, out);
}

RepoStatus user_find_by_id(sqlite3 *db, int64_t id, User *out)
{
    sqlite3_stmt *st;
    if (!prepare(db, "SELECT " USER_COLS " FROM users WHERE id = ?", &st)) {
        return REPO_ERR_DB;
    }
    sqlite3_bind_int64(st, 1, id);
    return read_user(st, out);
}

RepoStatus user_set_password_hash(sqlite3 *db, int64_t id, const char *password_hash)
{
    sqlite3_stmt *st;
    char now[DB_TIME_LEN];
    db_now(now);
    if (!prepare(db, "UPDATE users SET password_hash = ?, updated_at = ? WHERE id = ?", &st)) {
        return REPO_ERR_DB;
    }
    sqlite3_bind_text(st, 1, password_hash, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 2, now, -1, SQLITE_STATIC);
    sqlite3_bind_int64(st, 3, id);
    return run(st);
}

RepoStatus session_create(sqlite3 *db, int64_t user_id, const unsigned char token_hash[32],
                          const char *csrf_token, int64_t now, int64_t expires_at)
{
    sqlite3_stmt *st;
    char created[DB_TIME_LEN];
    db_now(created);
    if (!prepare(db,
                 "INSERT INTO sessions (user_id, token_hash, csrf_token, created_at, last_seen_at, expires_at)"
                 " VALUES (?, ?, ?, ?, ?, ?)",
                 &st)) {
        return REPO_ERR_DB;
    }
    sqlite3_bind_int64(st, 1, user_id);
    sqlite3_bind_blob(st, 2, token_hash, 32, SQLITE_STATIC);
    sqlite3_bind_text(st, 3, csrf_token, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 4, created, -1, SQLITE_STATIC);
    sqlite3_bind_int64(st, 5, now);
    sqlite3_bind_int64(st, 6, expires_at);
    return run(st);
}

RepoStatus session_find(sqlite3 *db, const unsigned char token_hash[32], int64_t now, Session *out)
{
    sqlite3_stmt *st;
    if (!prepare(db,
                 "SELECT id, user_id, csrf_token, last_seen_at FROM sessions"
                 " WHERE token_hash = ? AND expires_at > ?",
                 &st)) {
        return REPO_ERR_DB;
    }
    sqlite3_bind_blob(st, 1, token_hash, 32, SQLITE_STATIC);
    sqlite3_bind_int64(st, 2, now);
    int rc = sqlite3_step(st);
    if (rc == SQLITE_ROW) {
        out->id = sqlite3_column_int64(st, 0);
        out->user_id = sqlite3_column_int64(st, 1);
        copy_text(st, 2, out->csrf_token, sizeof out->csrf_token);
        out->last_seen_at = sqlite3_column_int64(st, 3);
    }
    sqlite3_finalize(st);
    return rc == SQLITE_ROW ? REPO_OK : rc == SQLITE_DONE ? REPO_NOT_FOUND : REPO_ERR_DB;
}

static RepoStatus exec_i64(sqlite3 *db, const char *sql, int64_t a, int64_t b, int n)
{
    sqlite3_stmt *st;
    if (!prepare(db, sql, &st)) {
        return REPO_ERR_DB;
    }
    sqlite3_bind_int64(st, 1, a);
    if (n > 1) {
        sqlite3_bind_int64(st, 2, b);
    }
    return run(st);
}

RepoStatus session_touch(sqlite3 *db, int64_t id, int64_t now)
{
    return exec_i64(db, "UPDATE sessions SET last_seen_at = ?2 WHERE id = ?1", id, now, 2);
}

RepoStatus session_delete(sqlite3 *db, int64_t id)
{
    return exec_i64(db, "DELETE FROM sessions WHERE id = ?", id, 0, 1);
}

RepoStatus session_purge_expired(sqlite3 *db, int64_t now)
{
    return exec_i64(db, "DELETE FROM sessions WHERE expires_at <= ?", now, 0, 1);
}

RepoStatus attempt_get(sqlite3 *db, const unsigned char key[32], int *failures, int64_t *locked_until,
                       int64_t *last_failure_at)
{
    sqlite3_stmt *st;
    *failures = 0;
    *locked_until = 0;
    *last_failure_at = 0;
    if (!prepare(db, "SELECT failures, locked_until, last_failure_at FROM login_attempts WHERE key = ?", &st)) {
        return REPO_ERR_DB;
    }
    sqlite3_bind_blob(st, 1, key, 32, SQLITE_STATIC);
    int rc = sqlite3_step(st);
    if (rc == SQLITE_ROW) {
        *failures = sqlite3_column_int(st, 0);
        *locked_until = sqlite3_column_int64(st, 1);
        *last_failure_at = sqlite3_column_int64(st, 2);
    }
    sqlite3_finalize(st);
    return rc == SQLITE_ROW ? REPO_OK : rc == SQLITE_DONE ? REPO_NOT_FOUND : REPO_ERR_DB;
}

RepoStatus attempt_put(sqlite3 *db, const unsigned char key[32], int failures, int64_t now,
                       int64_t locked_until)
{
    sqlite3_stmt *st;
    if (!prepare(db,
                 "INSERT INTO login_attempts (key, failures, last_failure_at, locked_until) VALUES (?, ?, ?, ?)"
                 " ON CONFLICT (key) DO UPDATE SET failures = excluded.failures,"
                 " last_failure_at = excluded.last_failure_at, locked_until = excluded.locked_until",
                 &st)) {
        return REPO_ERR_DB;
    }
    sqlite3_bind_blob(st, 1, key, 32, SQLITE_STATIC);
    sqlite3_bind_int(st, 2, failures);
    sqlite3_bind_int64(st, 3, now);
    sqlite3_bind_int64(st, 4, locked_until);
    return run(st);
}

RepoStatus attempt_clear(sqlite3 *db, const unsigned char key[32])
{
    sqlite3_stmt *st;
    if (!prepare(db, "DELETE FROM login_attempts WHERE key = ?", &st)) {
        return REPO_ERR_DB;
    }
    sqlite3_bind_blob(st, 1, key, 32, SQLITE_STATIC);
    return run(st);
}

RepoStatus attempt_purge(sqlite3 *db, int64_t before, int64_t now)
{
    return exec_i64(db, "DELETE FROM login_attempts WHERE last_failure_at < ?1 AND locked_until <= ?2",
                    before, now, 2);
}

RepoStatus secret_get_or_create(sqlite3 *db, const char *name, unsigned char out[32])
{
    sqlite3_stmt *st;
    unsigned char fresh[32];
    randombytes_buf(fresh, sizeof fresh);
    /* INSERT OR IGNORE + SELECT: duas partidas simultâneas ficam com o mesmo. */
    if (!prepare(db, "INSERT OR IGNORE INTO app_secrets (name, value) VALUES (?, ?)", &st)) {
        return REPO_ERR_DB;
    }
    sqlite3_bind_text(st, 1, name, -1, SQLITE_STATIC);
    sqlite3_bind_blob(st, 2, fresh, 32, SQLITE_STATIC);
    RepoStatus rs = run(st);
    sodium_memzero(fresh, sizeof fresh);
    if (rs != REPO_OK || !prepare(db, "SELECT value FROM app_secrets WHERE name = ?", &st)) {
        return REPO_ERR_DB;
    }
    sqlite3_bind_text(st, 1, name, -1, SQLITE_STATIC);
    rs = REPO_ERR_DB;
    if (sqlite3_step(st) == SQLITE_ROW && sqlite3_column_bytes(st, 0) == 32) {
        memcpy(out, sqlite3_column_blob(st, 0), 32);
        rs = REPO_OK;
    }
    sqlite3_finalize(st);
    return rs;
}

RepoStatus user_delete(sqlite3 *db, int64_t id)
{
    return exec_i64(db, "DELETE FROM users WHERE id = ?", id, 0, 1);
}

RepoStatus session_delete_user(sqlite3 *db, int64_t user_id)
{
    return exec_i64(db, "DELETE FROM sessions WHERE user_id = ?", user_id, 0, 1);
}

RepoStatus settings_get(sqlite3 *db, int64_t user_id, Settings *out)
{
    sqlite3_stmt *st;
    /* Sem linha: os padrões (os mesmos DEFAULT da tabela). */
    if (!prepare(db,
                 "SELECT coalesce(s.theme, 'night'), coalesce(s.node_type, 'true'), coalesce(s.default_parts, '[]'),"
                 " coalesce(s.moieties, ''), coalesce(s.show_antiscia, 0), coalesce(s.show_contra_antiscia, 0),"
                 " coalesce(s.chart_theme, 'sect'), coalesce(s.visual_colors, '')"
                 " FROM (SELECT 1) LEFT JOIN user_settings s ON s.user_id = ?",
                 &st)) {
        return REPO_ERR_DB;
    }
    sqlite3_bind_int64(st, 1, user_id);
    int rc = sqlite3_step(st);
    if (rc == SQLITE_ROW) {
        copy_text(st, 0, out->theme, sizeof out->theme);
        copy_text(st, 1, out->node_type, sizeof out->node_type);
        copy_text(st, 2, out->default_parts_json, sizeof out->default_parts_json);
        copy_text(st, 3, out->moieties_json, sizeof out->moieties_json);
        out->show_antiscia = sqlite3_column_int(st, 4) != 0;
        out->show_contra_antiscia = sqlite3_column_int(st, 5) != 0;
        copy_text(st, 6, out->chart_theme, sizeof out->chart_theme);
        copy_text(st, 7, out->visual_colors_json, sizeof out->visual_colors_json);
    }
    sqlite3_finalize(st);
    return rc == SQLITE_ROW ? REPO_OK : REPO_ERR_DB;
}

RepoStatus settings_put(sqlite3 *db, int64_t user_id, const Settings *in)
{
    sqlite3_stmt *st;
    if (!prepare(db,
                 "INSERT INTO user_settings (user_id, theme, node_type, default_parts, moieties, show_antiscia, show_contra_antiscia, chart_theme, visual_colors)"
                 " VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9) ON CONFLICT (user_id) DO UPDATE SET theme = excluded.theme,"
                 " node_type = excluded.node_type, default_parts = excluded.default_parts,"
                 " moieties = excluded.moieties, show_antiscia = excluded.show_antiscia,"
                 " show_contra_antiscia = excluded.show_contra_antiscia, chart_theme = excluded.chart_theme, visual_colors = excluded.visual_colors",
                 &st)) {
        return REPO_ERR_DB;
    }
    sqlite3_bind_int64(st, 1, user_id);
    sqlite3_bind_text(st, 2, in->theme, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 3, in->node_type, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 4, in->default_parts_json, -1, SQLITE_STATIC);
    if (in->moieties_json[0]) {
        sqlite3_bind_text(st, 5, in->moieties_json, -1, SQLITE_STATIC);
    } else {
        sqlite3_bind_null(st, 5);
    }
    sqlite3_bind_int(st, 6, in->show_antiscia);
    sqlite3_bind_int(st, 7, in->show_contra_antiscia);
    sqlite3_bind_text(st, 8, in->chart_theme, -1, SQLITE_STATIC);
    if (in->visual_colors_json[0]) sqlite3_bind_text(st, 9, in->visual_colors_json, -1, SQLITE_STATIC);
    else sqlite3_bind_null(st, 9);
    return run(st);
}
