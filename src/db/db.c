#define _POSIX_C_SOURCE 200809L /* gmtime_r */

#include "db.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <threads.h>
#include <time.h>

#include <sodium.h>

/* Migrações embutidas no build (src/db/migrations/NNNN_*.sql). */
#include "db_migrations.inc"

sqlite3 *db_open(const char *path, char *err, size_t err_len)
{
    sqlite3 *db = NULL;
    if (path == NULL ||
        sqlite3_open_v2(path, &db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, NULL) != SQLITE_OK) {
        snprintf(err, err_len, "não foi possível abrir %.200s: %s", path ? path : "(nulo)",
                 db ? sqlite3_errmsg(db) : "sem memória");
        sqlite3_close(db);
        return NULL;
    }
    sqlite3_busy_timeout(db, 5000);
    if (sqlite3_db_config(db, SQLITE_DBCONFIG_DEFENSIVE, 1, NULL) != SQLITE_OK ||
        sqlite3_db_config(db, SQLITE_DBCONFIG_TRUSTED_SCHEMA, 0, NULL) != SQLITE_OK) {
        snprintf(err, err_len, "não foi possível ativar o modo defensivo");
        sqlite3_close(db);
        return NULL;
    }
    char *msg = NULL;
    if (sqlite3_exec(db,
                     "PRAGMA journal_mode = WAL;"
                     "PRAGMA synchronous = NORMAL;"
                     "PRAGMA foreign_keys = ON;",
                     NULL, NULL, &msg) != SQLITE_OK) {
        snprintf(err, err_len, "pragmas: %s", msg ? msg : sqlite3_errmsg(db));
        sqlite3_free(msg);
        sqlite3_close(db);
        return NULL;
    }
    return db;
}

void db_close(sqlite3 *db)
{
    sqlite3_close(db);
}

sqlite3 *db_open_for_pool(const char *path)
{
    char err[256];
    sqlite3 *db = db_open(path, err, sizeof err);
    if (db == NULL) {
        fprintf(stderr, "db: %s\n", err);
    }
    return db;
}

int db_latest_version(void)
{
    return (int)(sizeof migrations / sizeof migrations[0]);
}

bool db_schema_version(sqlite3 *db, int *out)
{
    sqlite3_stmt *stmt;
    *out = 0;
    if (sqlite3_prepare_v2(db, "SELECT coalesce(max(version), 0) FROM schema_version", -1, &stmt,
                           NULL) != SQLITE_OK) {
        return false;
    }
    bool ok = sqlite3_step(stmt) == SQLITE_ROW;
    if (ok) {
        *out = sqlite3_column_int(stmt, 0);
    }
    sqlite3_finalize(stmt);
    return ok;
}

bool db_begin(sqlite3 *db)
{
    return sqlite3_exec(db, "BEGIN IMMEDIATE", NULL, NULL, NULL) == SQLITE_OK;
}

bool db_begin_read(sqlite3 *db)
{
    return sqlite3_exec(db, "BEGIN DEFERRED", NULL, NULL, NULL) == SQLITE_OK;
}

bool db_commit(sqlite3 *db)
{
    return sqlite3_exec(db, "COMMIT", NULL, NULL, NULL) == SQLITE_OK;
}

void db_rollback(sqlite3 *db)
{
    sqlite3_exec(db, "ROLLBACK", NULL, NULL, NULL);
}

/* Aplica uma migração dentro de uma transação já aberta. */
static bool apply_one(sqlite3 *db, int version, const char *sql, char *err, size_t err_len)
{
    char *msg = NULL;
    char now[DB_TIME_LEN];
    db_now(now);
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_exec(db, sql, NULL, NULL, &msg) != SQLITE_OK) {
        snprintf(err, err_len, "migração %d: %s", version, msg ? msg : sqlite3_errmsg(db));
        sqlite3_free(msg);
        return false;
    }
    bool ok = sqlite3_prepare_v2(db, "INSERT INTO schema_version (version, applied_at) VALUES (?, ?)", -1,
                                 &stmt, NULL) == SQLITE_OK &&
              sqlite3_bind_int(stmt, 1, version) == SQLITE_OK &&
              sqlite3_bind_text(stmt, 2, now, -1, SQLITE_TRANSIENT) == SQLITE_OK &&
              sqlite3_step(stmt) == SQLITE_DONE;
    if (!ok) {
        snprintf(err, err_len, "migração %d: %s", version, sqlite3_errmsg(db));
    }
    sqlite3_finalize(stmt);
    return ok;
}

bool db_migrate_list(sqlite3 *db, const char *const *list, int count, char *err, size_t err_len)
{
    char *msg = NULL;
    if (sqlite3_exec(db,
                     "CREATE TABLE IF NOT EXISTS schema_version ("
                     " version INTEGER PRIMARY KEY, applied_at TEXT NOT NULL) STRICT",
                     NULL, NULL, &msg) != SQLITE_OK) {
        snprintf(err, err_len, "schema_version: %s", msg ? msg : sqlite3_errmsg(db));
        sqlite3_free(msg);
        return false;
    }
    for (;;) {
        /* A versão é relida dentro da transação: outro processo pode ter
           migrado entre a partida e o BEGIN IMMEDIATE. */
        if (!db_begin(db)) {
            snprintf(err, err_len, "migração: %s", sqlite3_errmsg(db));
            return false;
        }
        int current;
        if (!db_schema_version(db, &current)) {
            snprintf(err, err_len, "schema_version: %s", sqlite3_errmsg(db));
            db_rollback(db);
            return false;
        }
        if (current > count) {
            snprintf(err, err_len, "banco na versão %d, mais nova que a deste binário (%d)", current, count);
            db_rollback(db);
            return false;
        }
        if (current == count) {
            db_rollback(db); /* nada a fazer */
            return true;
        }
        if (!apply_one(db, current + 1, list[current], err, err_len) || !db_commit(db)) {
            if (err[0] == '\0') {
                snprintf(err, err_len, "migração %d: %s", current + 1, sqlite3_errmsg(db));
            }
            db_rollback(db);
            return false;
        }
    }
}

bool db_migrate(sqlite3 *db, char *err, size_t err_len)
{
    if (err_len > 0) {
        err[0] = '\0';
    }
    return db_migrate_list(db, migrations, db_latest_version(), err, err_len);
}

static const char crockford[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";

void db_new_public_id(char out[DB_PUBLIC_ID_LEN + 1])
{
    unsigned char raw[16];
    randombytes_buf(raw, sizeof raw);
    /* 128 bits em 26 dígitos de 5 bits (o primeiro com só 3 bits úteis). */
    unsigned bits = 0, acc = 0;
    int o = DB_PUBLIC_ID_LEN;
    out[o] = '\0';
    for (int i = 15; i >= 0; i--) {
        acc |= (unsigned)raw[i] << bits;
        bits += 8;
        while (bits >= 5 && o > 0) {
            out[--o] = crockford[acc & 31];
            acc >>= 5;
            bits -= 5;
        }
    }
    while (o > 0) {
        out[--o] = crockford[acc & 31];
        acc >>= 5;
    }
    sodium_memzero(raw, sizeof raw);
}

bool db_public_id_is_valid(const char *id)
{
    if (id == NULL || strlen(id) != DB_PUBLIC_ID_LEN || id[0] > '7') {
        return false;
    }
    for (const char *p = id; *p; p++) {
        if (strchr(crockford, *p) == NULL) {
            return false;
        }
    }
    return true;
}

void db_now(char out[DB_TIME_LEN])
{
    time_t t = time(NULL);
    struct tm tm;
    gmtime_r(&t, &tm);
    strftime(out, DB_TIME_LEN, "%Y-%m-%dT%H:%M:%SZ", &tm);
}

/* --- pool ---------------------------------------------------------------- */

typedef struct {
    sqlite3 *db;
    bool in_use;
} PoolSlot;

struct DbPool {
    mtx_t lock;
    DbOpenFn open;
    DbCloseFn close;
    int size;
    char path[1024];
    PoolSlot slots[DB_POOL_MAX];
};

DbPool *db_pool_create(const char *path, int size, DbOpenFn open, DbCloseFn close)
{
    if (path == NULL || open == NULL || close == NULL || size < 1 || size > DB_POOL_MAX ||
        strlen(path) >= sizeof((DbPool *)0)->path) {
        return NULL;
    }
    DbPool *pool = calloc(1, sizeof *pool);
    if (pool == NULL || mtx_init(&pool->lock, mtx_plain) != thrd_success) {
        free(pool);
        return NULL;
    }
    pool->open = open;
    pool->close = close;
    pool->size = size;
    memcpy(pool->path, path, strlen(path) + 1);
    return pool;
}

void db_pool_destroy(DbPool *pool)
{
    if (pool == NULL) {
        return;
    }
    for (int i = 0; i < pool->size; i++) {
        if (pool->slots[i].db != NULL) {
            pool->close(pool->slots[i].db);
        }
    }
    mtx_destroy(&pool->lock);
    free(pool);
}

DbPoolStatus db_pool_take(DbPool *pool, sqlite3 **out)
{
    DbPoolStatus st = DB_POOL_EXHAUSTED;
    *out = NULL;
    mtx_lock(&pool->lock);
    for (int i = 0; i < pool->size; i++) {
        if (!pool->slots[i].in_use) {
            if (pool->slots[i].db == NULL) {
                pool->slots[i].db = pool->open(pool->path);
            }
            if (pool->slots[i].db != NULL) {
                pool->slots[i].in_use = true;
                *out = pool->slots[i].db;
                st = DB_POOL_OK;
            } else {
                st = DB_POOL_OPEN_FAILED;
            }
            break;
        }
    }
    mtx_unlock(&pool->lock);
    if (st == DB_POOL_EXHAUSTED) {
        fprintf(stderr, "db: pool esgotado (%d conexões)\n", pool->size);
    }
    return st;
}

/* Deixa a conexão limpa para o próximo pedido: um bug num repositório não
   pode vazar transação (e o lock de escrita) nem statements. */
static void reset_connection(sqlite3 *db)
{
    /* Só reseta os que estão em execução: finalizar seria errado, porque
       extensões como o FTS5 guardam statements próprios na conexão. */
    for (sqlite3_stmt *stmt = sqlite3_next_stmt(db, NULL); stmt; stmt = sqlite3_next_stmt(db, stmt)) {
        if (sqlite3_stmt_busy(stmt)) {
            fprintf(stderr, "db: statement em execução devolvido ao pool; resetado\n");
            sqlite3_reset(stmt);
        }
    }
    if (!sqlite3_get_autocommit(db)) {
        fprintf(stderr, "db: transação aberta devolvida ao pool; desfeita\n");
        db_rollback(db);
    }
}

void db_pool_give(DbPool *pool, sqlite3 *db)
{
    if (db == NULL) {
        return;
    }
    reset_connection(db);
    mtx_lock(&pool->lock);
    for (int i = 0; i < pool->size; i++) {
        if (pool->slots[i].db == db) {
            pool->slots[i].in_use = false;
        }
    }
    mtx_unlock(&pool->lock);
}
