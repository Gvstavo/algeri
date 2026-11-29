#include "geo_repo.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "sqlite3.h"

static bool schema_matches(sqlite3 *db)
{
    sqlite3_stmt *stmt;
    bool ok = false;
    if (sqlite3_prepare_v2(db, "SELECT value FROM meta WHERE key = 'schema_version'", -1, &stmt,
                           NULL) != SQLITE_OK) {
        return false;
    }
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        const unsigned char *v = sqlite3_column_text(stmt, 0);
        ok = v != NULL && strcmp((const char *)v, GEO_SCHEMA_VERSION) == 0;
    }
    sqlite3_finalize(stmt);
    return ok;
}

sqlite3 *geo_repo_open(const char *path)
{
    sqlite3 *db = NULL;
    if (path == NULL || sqlite3_open_v2(path, &db, SQLITE_OPEN_READONLY, NULL) != SQLITE_OK ||
        !schema_matches(db)) {
        sqlite3_close(db);
        return NULL;
    }
    sqlite3_busy_timeout(db, 2000);
    return db;
}

void geo_repo_close(sqlite3 *db)
{
    sqlite3_close(db);
}

/*
 * Tamanho do separador que começa em p (0 se não é separador). Separam termos:
 * espaço e pontuação ASCII; espaços e pontuação Latin-1 (U+00A0..U+00BF, como
 * NBSP, « e »); pontuação geral U+2000..U+203F (travessões, aspas tipográficas,
 * reticências); e caracteres de 4 bytes (emoji). Os demais bytes UTF-8 fazem
 * parte do termo, e o tokenizador unicode61 cuida deles.
 */
static size_t separator_len(const unsigned char *p)
{
    unsigned char c = p[0];
    if (c < 0x80) {
        bool word = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
        return word ? 0 : 1;
    }
    if (c == 0xC2 && p[1] >= 0xA0 && p[1] <= 0xBF) {
        return 2;
    }
    if (c == 0xE2 && p[1] == 0x80 && p[2] >= 0x80 && p[2] <= 0xBF) {
        return 3;
    }
    if (c >= 0xF0 && c <= 0xF4 && p[1] >= 0x80 && p[2] >= 0x80 && p[3] >= 0x80) {
        return 4;
    }
    return 0;
}

/* Comprimento do termo que começa em p (até o próximo separador). */
static size_t term_len(const unsigned char *p)
{
    size_t n = 0;
    while (p[n] != '\0' && separator_len(p + n) == 0) {
        n++;
    }
    return n;
}

typedef struct {
    const unsigned char *start;
    size_t len;
} Term;

static bool already_seen(const Term *terms, int count, const unsigned char *start, size_t len)
{
    for (int i = 0; i < count; i++) {
        if (terms[i].len == len && memcmp(terms[i].start, start, len) == 0) {
            return true;
        }
    }
    return false;
}

bool geo_build_fts_query(const char *text, char *out, size_t out_len)
{
    if (text == NULL || out == NULL || out_len == 0 || strlen(text) > GEO_MAX_QUERY_BYTES) {
        return false;
    }

    Term terms[GEO_MAX_TERMS];
    int count = 0;
    const unsigned char *p = (const unsigned char *)text;
    while (*p != '\0' && count < GEO_MAX_TERMS) {
        size_t sep = separator_len(p); /* nunca atravessa o '\0' final */
        if (sep > 0) {
            p += sep;
            continue;
        }
        size_t len = term_len(p);
        if (len >= GEO_MIN_TERM_BYTES && !already_seen(terms, count, p, len)) {
            terms[count++] = (Term){.start = p, .len = len};
        }
        p += len;
    }
    if (count == 0) {
        return false;
    }

    size_t pos = 0;
    for (int i = 0; i < count; i++) {
        /* " AND " + aspas + termo + aspas + '*', mais o '\0' final. */
        size_t need = (i > 0 ? 5 : 0) + terms[i].len + 3;
        if (pos + need + 1 > out_len) {
            return false;
        }
        if (i > 0) {
            memcpy(out + pos, " AND ", 5);
            pos += 5;
        }
        out[pos++] = '"';
        memcpy(out + pos, terms[i].start, terms[i].len); /* sem aspas: são separador */
        pos += terms[i].len;
        out[pos++] = '"';
        out[pos++] = '*';
    }
    out[pos] = '\0';
    return true;
}

bool geo_timezone_is_well_formed(const char *tz)
{
    if (tz == NULL || tz[0] == '\0' || tz[0] == '/' || strlen(tz) > GEO_MAX_TIMEZONE_BYTES ||
        strstr(tz, "..") != NULL || tz[strlen(tz) - 1] == '/') {
        return false;
    }
    for (const char *c = tz; *c; c++) {
        bool ok = (*c >= 'A' && *c <= 'Z') || (*c >= 'a' && *c <= 'z') ||
                  (*c >= '0' && *c <= '9') || *c == '_' || *c == '+' || *c == '-' || *c == '/';
        if (!ok) {
            return false;
        }
    }
    return true;
}

/* Copia texto UTF-8 truncando numa fronteira de caractere. */
static void copy_text(char *dst, size_t dst_len, sqlite3_stmt *stmt, int col)
{
    const char *s = (const char *)sqlite3_column_text(stmt, col);
    size_t n = s ? strlen(s) : 0;
    if (n >= dst_len) {
        n = dst_len - 1;
        while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80) {
            n--; /* recua até o início de um caractere */
        }
    }
    if (n > 0) {
        memcpy(dst, s, n);
    }
    dst[n] = '\0';
}

/* Prazo da consulta, verificado pelo progress handler do SQLite. */
typedef struct {
    struct timespec deadline;
    bool expired;
} Deadline;

static int check_deadline(void *arg)
{
    Deadline *d = arg;
    struct timespec now;
    if (timespec_get(&now, TIME_UTC) == 0) {
        return 0;
    }
    if (now.tv_sec > d->deadline.tv_sec ||
        (now.tv_sec == d->deadline.tv_sec && now.tv_nsec >= d->deadline.tv_nsec)) {
        d->expired = true;
        return 1; /* interrompe a consulta */
    }
    return 0;
}

GeoStatus geo_search(sqlite3 *db, const char *text, int limit, GeoCity *out, int *count)
{
    /* A ordenação e o LIMIT rodam antes dos joins: os joins só tocam as
       linhas que vão ser devolvidas. */
    static const char sql[] =
        "SELECT c.id, c.name, COALESCE(a.name, ''), c.country_code,"
        "       COALESCE(k.name, ''), c.latitude, c.longitude, c.population, c.timezone"
        "  FROM (SELECT f.rowid AS id,"
        "               f.rowid IN (SELECT rowid FROM cities_fts WHERE cities_fts MATCH ?3)"
        "                 AS main_hit,"
        "               c.population AS population"
        "          FROM cities_fts f JOIN cities c ON c.id = f.rowid"
        "         WHERE cities_fts MATCH ?1"
        "         ORDER BY main_hit DESC, population DESC, id"
        "         LIMIT ?2) s"
        "  JOIN cities c ON c.id = s.id"
        "  LEFT JOIN admin1 a ON a.code = c.country_code || '.' || c.admin1_code"
        "  LEFT JOIN countries k ON k.code = c.country_code"
        " ORDER BY s.main_hit DESC, s.population DESC, s.id";
    char query[GEO_MAX_QUERY_BYTES * 2 + GEO_MAX_TERMS * 10];
    char name_query[sizeof query + 32];

    if (count == NULL) {
        return GEO_ERR_INVALID_QUERY;
    }
    *count = 0;
    if (db == NULL || out == NULL || limit < 1 || limit > GEO_MAX_RESULTS ||
        !geo_build_fts_query(text, query, sizeof query)) {
        return GEO_ERR_INVALID_QUERY;
    }
    /* Mesma consulta restrita às colunas do nome principal. */
    snprintf(name_query, sizeof name_query, "{name asciiname} : (%s)", query);

    Deadline deadline = {.expired = false};
    if (timespec_get(&deadline.deadline, TIME_UTC) == 0) {
        return GEO_ERR_DB;
    }
    deadline.deadline.tv_nsec += (long)GEO_QUERY_DEADLINE_MS * 1000000L;
    deadline.deadline.tv_sec += deadline.deadline.tv_nsec / 1000000000L;
    deadline.deadline.tv_nsec %= 1000000000L;
    sqlite3_progress_handler(db, 1000, check_deadline, &deadline);

    sqlite3_stmt *stmt = NULL;
    GeoStatus status = GEO_ERR_DB;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, query, -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(stmt, 2, limit);
        sqlite3_bind_text(stmt, 3, name_query, -1, SQLITE_TRANSIENT);

        int rc;
        while ((rc = sqlite3_step(stmt)) == SQLITE_ROW && *count < limit) {
            GeoCity *c = &out[(*count)++];
            c->id = sqlite3_column_int64(stmt, 0);
            copy_text(c->name, sizeof c->name, stmt, 1);
            copy_text(c->admin1, sizeof c->admin1, stmt, 2);
            copy_text(c->country_code, sizeof c->country_code, stmt, 3);
            copy_text(c->country, sizeof c->country, stmt, 4);
            c->latitude = sqlite3_column_double(stmt, 5);
            c->longitude = sqlite3_column_double(stmt, 6);
            c->population = sqlite3_column_int64(stmt, 7);
            copy_text(c->timezone, sizeof c->timezone, stmt, 8);
        }
        if (rc == SQLITE_DONE || rc == SQLITE_ROW) {
            status = GEO_OK;
        } else if (deadline.expired) {
            status = GEO_ERR_TIMEOUT;
        }
    }
    sqlite3_finalize(stmt);
    sqlite3_progress_handler(db, 0, NULL, NULL);
    if (status != GEO_OK) {
        *count = 0;
    }
    return status;
}

void geo_repo_import_date(sqlite3 *db, char *out, size_t out_len)
{
    sqlite3_stmt *stmt;
    if (out_len == 0) {
        return;
    }
    out[0] = '\0';
    if (db == NULL ||
        sqlite3_prepare_v2(db, "SELECT value FROM meta WHERE key = 'imported_at'", -1, &stmt, NULL) !=
            SQLITE_OK) {
        return;
    }
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        const char *v = (const char *)sqlite3_column_text(stmt, 0);
        if (v != NULL) {
            snprintf(out, out_len, "%.10s", v);
        }
    }
    sqlite3_finalize(stmt);
}
