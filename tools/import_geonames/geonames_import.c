/* gmtime_r, open, fsync (POSIX.1-2008). */
#define _POSIX_C_SOURCE 200809L

#include "geonames_import.h"

#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "geo_repo.h"
#include "sqlite3.h"

/* Maior linha aceita; acima disso a linha é descartada. */
#define MAX_LINE 65536
#define MAX_FIELDS 20

/* Colunas do cities1000.txt (formato "geoname" do GeoNames). */
enum {
    COL_ID = 0,
    COL_NAME = 1,
    COL_ASCIINAME = 2,
    COL_ALTERNATES = 3,
    COL_LAT = 4,
    COL_LON = 5,
    COL_COUNTRY = 8,
    COL_ADMIN1 = 10,
    COL_POPULATION = 14,
    COL_TIMEZONE = 17,
    CITY_COLUMNS = 19,
};

/*
 * Correções conhecidas de zona IANA em entradas do GeoNames (decisão 0005).
 * Aplicadas na importação; os arquivos brutos não são alterados.
 */
static const struct {
    long long id;
    const char *timezone;
} timezone_fixes[] = {
    /* "Fernando de Noronha (Distrito Estadual)": o GeoNames traz America/Recife
       (UTC−3), mas o arquipélago usa America/Noronha (UTC−2). */
    {6317136, "America/Noronha"},
};

static const char *fixed_timezone(long long id, const char *timezone)
{
    for (size_t i = 0; i < sizeof timezone_fixes / sizeof timezone_fixes[0]; i++) {
        if (timezone_fixes[i].id == id) {
            return timezone_fixes[i].timezone;
        }
    }
    return timezone;
}

static const char *const schema_sql =
    "PRAGMA journal_mode=OFF;"
    "PRAGMA synchronous=OFF;"
    "CREATE TABLE meta (key TEXT PRIMARY KEY, value TEXT NOT NULL);"
    "CREATE TABLE countries (code TEXT PRIMARY KEY, name TEXT NOT NULL);"
    "CREATE TABLE admin1 (code TEXT PRIMARY KEY, name TEXT NOT NULL);"
    "CREATE TABLE cities ("
    "  id INTEGER PRIMARY KEY,"
    "  name TEXT NOT NULL,"
    "  asciiname TEXT NOT NULL,"
    "  alternatenames TEXT NOT NULL,"
    "  country_code TEXT NOT NULL,"
    "  admin1_code TEXT NOT NULL,"
    "  latitude REAL NOT NULL,"
    "  longitude REAL NOT NULL,"
    "  population INTEGER NOT NULL,"
    "  timezone TEXT NOT NULL);"
    "CREATE INDEX cities_country_admin1 ON cities (country_code, admin1_code);"
    "CREATE VIRTUAL TABLE cities_fts USING fts5("
    "  name, asciiname, alternatenames,"
    "  content='cities', content_rowid='id',"
    "  tokenize='unicode61 remove_diacritics 2',"
    "  prefix='2 3');";

static void set_error(char *err, size_t err_len, const char *what, const char *detail)
{
    if (err && err_len > 0) {
        snprintf(err, err_len, "%s%s%.200s", what, detail ? ": " : "", detail ? detail : "");
    }
}

/* Divide a linha (sem o '\n') em campos separados por TAB, no próprio buffer. */
static int split_tabs(char *line, char *fields[MAX_FIELDS])
{
    int n = 0;
    char *p = line;
    while (n < MAX_FIELDS) {
        fields[n++] = p;
        char *tab = strchr(p, '\t');
        if (tab == NULL) {
            break;
        }
        *tab = '\0';
        p = tab + 1;
    }
    return n;
}

static void chomp(char *line, size_t *len)
{
    while (*len > 0 && (line[*len - 1] == '\n' || line[*len - 1] == '\r')) {
        line[--*len] = '\0';
    }
}

static bool parse_double_field(const char *s, double lo, double hi, double *out)
{
    char *end;
    errno = 0;
    double v = strtod(s, &end);
    if (errno != 0 || end == s || *end != '\0' || !isfinite(v) || v < lo || v > hi) {
        return false;
    }
    *out = v;
    return true;
}

static bool parse_int_field(const char *s, long long lo, long long *out)
{
    char *end;
    errno = 0;
    long long v = strtoll(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0' || v < lo) {
        return false;
    }
    *out = v;
    return true;
}

typedef struct {
    sqlite3 *db;
    char line[MAX_LINE + 2]; /* linha + '\n' + '\0' */
    GeonamesStats *stats;
    char *err;
    size_t err_len;
} Importer;

static bool exec_sql(Importer *im, const char *sql)
{
    char *msg = NULL;
    if (sqlite3_exec(im->db, sql, NULL, NULL, &msg) != SQLITE_OK) {
        set_error(im->err, im->err_len, "erro de SQL", msg);
        sqlite3_free(msg);
        return false;
    }
    return true;
}

static bool prepare(Importer *im, const char *sql, sqlite3_stmt **stmt)
{
    if (sqlite3_prepare_v2(im->db, sql, -1, stmt, NULL) != SQLITE_OK) {
        set_error(im->err, im->err_len, "erro ao preparar SQL", sqlite3_errmsg(im->db));
        return false;
    }
    return true;
}

static bool step_done(Importer *im, sqlite3_stmt *stmt)
{
    int rc = sqlite3_step(stmt);
    sqlite3_reset(stmt);
    sqlite3_clear_bindings(stmt);
    if (rc != SQLITE_DONE) {
        set_error(im->err, im->err_len, "erro ao gravar", sqlite3_errmsg(im->db));
        return false;
    }
    return true;
}

/* Descarta o resto de uma linha longa demais, até o próximo '\n'. */
static void skip_rest_of_line(FILE *in)
{
    int c;
    while ((c = getc(in)) != EOF && c != '\n') {
    }
}

/*
 * Lê a próxima linha útil num buffer fixo (memória limitada a MAX_LINE):
 * pula comentários (#) e linhas vazias; descarta (e conta) linhas longas
 * demais. Devolve false no fim do arquivo ou em erro.
 */
static bool next_line(Importer *im, FILE *in, bool *read_error)
{
    for (;;) {
        if (fgets(im->line, sizeof im->line, in) == NULL) {
            *read_error = ferror(in) != 0;
            if (*read_error) {
                set_error(im->err, im->err_len, "erro de leitura", strerror(errno));
            }
            return false;
        }
        size_t len = strlen(im->line);
        bool complete = len > 0 && im->line[len - 1] == '\n';
        if (!complete && len == sizeof im->line - 1) {
            skip_rest_of_line(in);
            im->stats->skipped++;
            continue;
        }
        chomp(im->line, &len);
        if (len == 0 || im->line[0] == '#') {
            continue;
        }
        return true;
    }
}

/* Conta a linha como gravada, ou como descartada se era duplicata. */
static void count_insert(Importer *im, long *counter)
{
    if (sqlite3_changes(im->db) > 0) {
        (*counter)++;
    } else {
        im->stats->skipped++;
    }
}

static bool import_countries(Importer *im, FILE *in)
{
    sqlite3_stmt *stmt;
    if (!prepare(im, "INSERT OR IGNORE INTO countries (code, name) VALUES (?, ?)", &stmt)) {
        return false;
    }
    bool ok = true, read_error = false;
    char *f[MAX_FIELDS];
    while (ok && next_line(im, in, &read_error)) {
        int n = split_tabs(im->line, f);
        /* countryInfo: 0 ISO, ..., 4 nome do país. */
        if (n < 5 || strlen(f[0]) != 2 || f[4][0] == '\0') {
            im->stats->skipped++;
            continue;
        }
        sqlite3_bind_text(stmt, 1, f[0], -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, f[4], -1, SQLITE_TRANSIENT);
        ok = step_done(im, stmt);
        if (ok) {
            count_insert(im, &im->stats->countries);
        }
    }
    sqlite3_finalize(stmt);
    return ok && !read_error;
}

static bool import_admin1(Importer *im, FILE *in)
{
    sqlite3_stmt *stmt;
    if (!prepare(im, "INSERT OR IGNORE INTO admin1 (code, name) VALUES (?, ?)", &stmt)) {
        return false;
    }
    bool ok = true, read_error = false;
    char *f[MAX_FIELDS];
    while (ok && next_line(im, in, &read_error)) {
        int n = split_tabs(im->line, f);
        /* admin1CodesASCII: 0 "BR.27", 1 nome, 2 nome ASCII, 3 geonameid. */
        if (n < 2 || strchr(f[0], '.') == NULL || f[1][0] == '\0') {
            im->stats->skipped++;
            continue;
        }
        sqlite3_bind_text(stmt, 1, f[0], -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, f[1], -1, SQLITE_TRANSIENT);
        ok = step_done(im, stmt);
        if (ok) {
            count_insert(im, &im->stats->admin1);
        }
    }
    sqlite3_finalize(stmt);
    return ok && !read_error;
}

static bool import_cities(Importer *im, FILE *in)
{
    sqlite3_stmt *stmt;
    if (!prepare(im,
                 "INSERT OR IGNORE INTO cities (id, name, asciiname, alternatenames, country_code,"
                 " admin1_code, latitude, longitude, population, timezone)"
                 " VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)",
                 &stmt)) {
        return false;
    }
    bool ok = true, read_error = false;
    char *f[MAX_FIELDS];
    while (ok && next_line(im, in, &read_error)) {
        int n = split_tabs(im->line, f);
        long long id, population;
        double lat, lon;
        if (n != CITY_COLUMNS || !parse_int_field(f[COL_ID], 1, &id) ||
            !parse_double_field(f[COL_LAT], -90.0, 90.0, &lat) ||
            !parse_double_field(f[COL_LON], -180.0, 180.0, &lon) || f[COL_NAME][0] == '\0' ||
            strlen(f[COL_COUNTRY]) != 2 ||
            !geo_timezone_is_well_formed(fixed_timezone(id, f[COL_TIMEZONE]))) {
            im->stats->skipped++;
            continue;
        }
        if (!parse_int_field(f[COL_POPULATION], 0, &population)) {
            population = 0;
        }
        sqlite3_bind_int64(stmt, 1, id);
        sqlite3_bind_text(stmt, 2, f[COL_NAME], -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 3, f[COL_ASCIINAME], -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 4, f[COL_ALTERNATES], -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 5, f[COL_COUNTRY], -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 6, f[COL_ADMIN1], -1, SQLITE_TRANSIENT);
        sqlite3_bind_double(stmt, 7, lat);
        sqlite3_bind_double(stmt, 8, lon);
        sqlite3_bind_int64(stmt, 9, population);
        sqlite3_bind_text(stmt, 10, fixed_timezone(id, f[COL_TIMEZONE]), -1, SQLITE_TRANSIENT);
        ok = step_done(im, stmt);
        if (ok) {
            count_insert(im, &im->stats->cities);
        }
    }
    sqlite3_finalize(stmt);
    return ok && !read_error;
}

static bool write_meta(Importer *im)
{
    sqlite3_stmt *stmt;
    if (!prepare(im, "INSERT INTO meta (key, value) VALUES (?, ?)", &stmt)) {
        return false;
    }
    char now[32], cities[32];
    time_t t = time(NULL);
    struct tm tm_utc;
    if (gmtime_r(&t, &tm_utc) == NULL ||
        strftime(now, sizeof now, "%Y-%m-%dT%H:%M:%SZ", &tm_utc) == 0) {
        snprintf(now, sizeof now, "desconhecida");
    }
    snprintf(cities, sizeof cities, "%ld", im->stats->cities);
    const char *pairs[][2] = {
        {"source", "GeoNames cities1000 (https://www.geonames.org/)"},
        {"license", "CC BY 4.0"},
        {"imported_at", now},
        {"cities", cities},
        {"schema_version", GEO_SCHEMA_VERSION},
    };
    bool ok = true;
    for (size_t i = 0; ok && i < sizeof pairs / sizeof pairs[0]; i++) {
        sqlite3_bind_text(stmt, 1, pairs[i][0], -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 2, pairs[i][1], -1, SQLITE_TRANSIENT);
        ok = step_done(im, stmt);
    }
    sqlite3_finalize(stmt);
    return ok;
}

/* Grava em disco o arquivo e a entrada do diretório (rename durável). */
static bool sync_path(const char *path, int flags)
{
    int fd = open(path, flags);
    if (fd < 0) {
        return false;
    }
    bool ok = fsync(fd) == 0;
    close(fd);
    return ok;
}

static void parent_dir(const char *path, char *dir, size_t dir_len)
{
    const char *slash = strrchr(path, '/');
    if (slash == NULL) {
        snprintf(dir, dir_len, ".");
    } else if (slash == path) {
        snprintf(dir, dir_len, "/");
    } else {
        snprintf(dir, dir_len, "%.*s", (int)(slash - path), path);
    }
}

bool geonames_import(FILE *cities, FILE *admin1, FILE *countries, const char *out_path,
                     GeonamesStats *stats, char *err, size_t err_len)
{
    char tmp_path[4096];
    if (out_path == NULL ||
        snprintf(tmp_path, sizeof tmp_path, "%s.tmp", out_path) >= (int)sizeof tmp_path) {
        set_error(err, err_len, "caminho de saída inválido", NULL);
        return false;
    }
    memset(stats, 0, sizeof *stats);
    remove(tmp_path); /* sobra de uma importação interrompida */

    Importer *im = calloc(1, sizeof *im); /* o buffer de linha é grande */
    if (im == NULL) {
        set_error(err, err_len, "sem memória", NULL);
        return false;
    }
    im->stats = stats;
    im->err = err;
    im->err_len = err_len;
    /* NOFOLLOW: não escrever através de um symlink plantado no .tmp. */
    if (sqlite3_open_v2(tmp_path, &im->db,
                        SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_NOFOLLOW,
                        NULL) != SQLITE_OK) {
        set_error(err, err_len, "não foi possível criar o banco",
                  im->db ? sqlite3_errmsg(im->db) : NULL);
        sqlite3_close(im->db);
        free(im);
        return false;
    }

    bool ok = exec_sql(im, schema_sql) && exec_sql(im, "BEGIN") &&
              import_countries(im, countries) && import_admin1(im, admin1) &&
              import_cities(im, cities) && write_meta(im) &&
              exec_sql(im, "INSERT INTO cities_fts (cities_fts) VALUES ('rebuild')") &&
              exec_sql(im, "INSERT INTO cities_fts (cities_fts) VALUES ('optimize')") &&
              exec_sql(im, "COMMIT");
    if (ok && stats->cities == 0) {
        set_error(err, err_len, "nenhuma cidade válida na entrada", NULL);
        ok = false;
    }

    if (sqlite3_close(im->db) != SQLITE_OK && ok) {
        set_error(err, err_len, "erro ao fechar o banco", NULL);
        ok = false;
    }
    free(im);

    /* journal_mode e synchronous estão desligados (velocidade): grava o
       arquivo em disco antes de publicá-lo, e o diretório depois. */
    if (ok && !sync_path(tmp_path, O_RDONLY)) {
        set_error(err, err_len, "não foi possível gravar o banco em disco", strerror(errno));
        ok = false;
    }
    if (ok && rename(tmp_path, out_path) != 0) {
        set_error(err, err_len, "não foi possível renomear o banco", strerror(errno));
        ok = false;
    }
    if (ok) {
        char dir[4096];
        parent_dir(out_path, dir, sizeof dir);
        sync_path(dir, O_RDONLY); /* melhor esforço */
    }
    if (!ok) {
        remove(tmp_path);
    }
    return ok;
}
