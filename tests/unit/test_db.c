/* Testes do data.db: migrações, restrições do esquema, ids e pool. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <sodium.h>

#include "db.h"
#include "unity.h"

#define DB_PATH ALGEDI_TEST_TMP "/test_data.db"

static sqlite3 *db;

static void remove_db(void)
{
    unlink(DB_PATH);
    unlink(DB_PATH "-wal");
    unlink(DB_PATH "-shm");
}

void setUp(void)
{
    char err[256];
    remove_db();
    db = db_open(DB_PATH, err, sizeof err);
    TEST_ASSERT_NOT_NULL_MESSAGE(db, err);
    TEST_ASSERT_TRUE_MESSAGE(db_migrate(db, err, sizeof err), err);
}

void tearDown(void)
{
    db_close(db);
    remove_db();
}

static int exec(const char *sql)
{
    return sqlite3_exec(db, sql, NULL, NULL, NULL);
}

static int scalar(const char *sql)
{
    sqlite3_stmt *st;
    int v = -1;
    if (sqlite3_prepare_v2(db, sql, -1, &st, NULL) == SQLITE_OK && sqlite3_step(st) == SQLITE_ROW) {
        v = sqlite3_column_int(st, 0);
    }
    sqlite3_finalize(st);
    return v;
}

#define USER(id, email)                                                                          \
    "INSERT INTO users VALUES (" #id ", 'P" #id "', '" email "', '$argon2id$v', 'n', 't', 't')"
#define CHART(id, user)                                                                          \
    "INSERT INTO charts (id, public_id, user_id, name, birth_local, latitude, longitude, tz_id, time_mode," \
    " node_type, utc_offset_sec, offset_source, is_dst, tzdata_version, created_at, updated_at)" \
    " VALUES (" #id ", 'C" #id "', " #user ", 'n', '1990-05-15T10:30:00', 0, 0, 'Etc/UTC', 'auto', 'true', 0," \
    " 'tzdata', 0, '2026f', 't', 't')"

static void test_migrate_idempotent(void)
{
    char err[256];
    int v;
    TEST_ASSERT_TRUE(db_schema_version(db, &v));
    TEST_ASSERT_EQUAL_INT(db_latest_version(), v);
    TEST_ASSERT_TRUE(db_migrate(db, err, sizeof err));
    TEST_ASSERT_EQUAL_INT(db_latest_version(), scalar("SELECT count(*) FROM schema_version"));
    TEST_ASSERT_EQUAL_INT(1, scalar("PRAGMA foreign_keys"));
    TEST_ASSERT_EQUAL_INT(1, scalar("SELECT journal_mode = 'wal' FROM pragma_journal_mode"));
}

static void test_newer_schema_rejected(void)
{
    char err[256];
    TEST_ASSERT_EQUAL_INT(SQLITE_OK, exec("INSERT INTO schema_version VALUES (999, 't')"));
    TEST_ASSERT_FALSE(db_migrate(db, err, sizeof err));
    TEST_ASSERT_NOT_NULL(strstr(err, "mais nova"));
}

static void test_constraints(void)
{
    TEST_ASSERT_EQUAL_INT(SQLITE_OK, exec(USER(1, "a@x")));
    TEST_ASSERT_EQUAL_INT(SQLITE_OK, exec(USER(2, "b@x")));
    TEST_ASSERT_NOT_EQUAL(SQLITE_OK, exec(USER(3, "a@x"))); /* e-mail único */
    TEST_ASSERT_EQUAL_INT(SQLITE_OK, exec(CHART(10, 1)));
    TEST_ASSERT_NOT_EQUAL(SQLITE_OK, exec(CHART(11, 99))); /* usuário inexistente */
    /* Nota do usuário 2 apontando para o mapa do usuário 1: FK composta recusa. */
    TEST_ASSERT_NOT_EQUAL(SQLITE_OK, exec("INSERT INTO notes (public_id, user_id, chart_id, created_at,"
                                          " updated_at) VALUES ('N1', 2, 10, 't', 't')"));
    TEST_ASSERT_EQUAL_INT(SQLITE_OK, exec("INSERT INTO notes (public_id, user_id, chart_id, created_at,"
                                          " updated_at) VALUES ('N2', 1, 10, 't', 't')"));
    TEST_ASSERT_EQUAL_INT(SQLITE_OK, exec("INSERT INTO notes (public_id, user_id, chart_id, created_at,"
                                          " updated_at) VALUES ('N3', 2, NULL, 't', 't')"));
    TEST_ASSERT_NOT_EQUAL(SQLITE_OK, exec("INSERT INTO user_settings (user_id, theme) VALUES (1, 'x')"));
    /* STRICT: tipo errado é recusado. */
    TEST_ASSERT_NOT_EQUAL(SQLITE_OK, exec("UPDATE charts SET is_dst = 'sim' WHERE id = 10"));
    /* Exclusão de conta em cascata. */
    TEST_ASSERT_EQUAL_INT(SQLITE_OK, exec("INSERT INTO sessions VALUES (1, 1, zeroblob(32), 'c', 't', 0, 0)"));
    TEST_ASSERT_NOT_EQUAL(SQLITE_OK, exec("INSERT INTO sessions VALUES (2, 1, x'00', 'c', 't', 0, 0)"));
    TEST_ASSERT_NOT_EQUAL(SQLITE_OK, exec("INSERT INTO users VALUES (5, 'P5', 'Ana@x', '$argon2id$v', 'n', 't', 't')"));
    TEST_ASSERT_NOT_EQUAL(SQLITE_OK, exec("INSERT INTO users VALUES (6, 'P6', 'c@x', 'senha', 'n', 't', 't')"));
    /* Manual sem offset e LMT com fonte tzdata: recusados. */
    TEST_ASSERT_NOT_EQUAL(SQLITE_OK, exec("UPDATE charts SET time_mode = 'manual' WHERE id = 10"));
    TEST_ASSERT_NOT_EQUAL(SQLITE_OK, exec("UPDATE charts SET time_mode = 'lmt' WHERE id = 10"));
    TEST_ASSERT_NOT_EQUAL(SQLITE_OK, exec("UPDATE charts SET tz_id = '' WHERE id = 10"));
    TEST_ASSERT_EQUAL_INT(SQLITE_OK, exec("DELETE FROM users WHERE id = 1"));
    TEST_ASSERT_EQUAL_INT(0, scalar("SELECT count(*) FROM charts"));
    TEST_ASSERT_EQUAL_INT(1, scalar("SELECT count(*) FROM notes"));
    TEST_ASSERT_EQUAL_INT(0, scalar("SELECT count(*) FROM sessions"));
}

static void test_failed_migration_rolls_back(void)
{
    char err[256];
    const char *const list[] = {"CREATE TABLE a (x INTEGER) STRICT;",
                                "CREATE TABLE b (x INTEGER) STRICT; INSERT INTO nada VALUES (1);"};
    sqlite3 *other = db_open(ALGEDI_TEST_TMP "/test_mig.db", err, sizeof err);
    TEST_ASSERT_NOT_NULL(other);
    TEST_ASSERT_FALSE(db_migrate_list(other, list, 2, err, sizeof err));
    TEST_ASSERT_NOT_NULL(strstr(err, "migração 2"));
    int v;
    TEST_ASSERT_TRUE(db_schema_version(other, &v));
    TEST_ASSERT_EQUAL_INT(1, v);
    TEST_ASSERT_TRUE(sqlite3_get_autocommit(other));
    TEST_ASSERT_NOT_EQUAL(SQLITE_OK, sqlite3_exec(other, "SELECT * FROM b", NULL, NULL, NULL));
    db_close(other);
    unlink(ALGEDI_TEST_TMP "/test_mig.db");
    unlink(ALGEDI_TEST_TMP "/test_mig.db-wal");
    unlink(ALGEDI_TEST_TMP "/test_mig.db-shm");
}

static void test_public_id(void)
{
    char a[DB_PUBLIC_ID_LEN + 1], b[DB_PUBLIC_ID_LEN + 1];
    for (int i = 0; i < 1000; i++) {
        db_new_public_id(a);
        TEST_ASSERT_EQUAL_INT(DB_PUBLIC_ID_LEN, (int)strlen(a));
        TEST_ASSERT_TRUE_MESSAGE(db_public_id_is_valid(a), a);
    }
    db_new_public_id(b);
    TEST_ASSERT_NOT_EQUAL(0, strcmp(a, b));
    TEST_ASSERT_FALSE(db_public_id_is_valid("01JDZ7Q2W8T3M4N5P6R7S8T9V"));   /* 25 */
    TEST_ASSERT_FALSE(db_public_id_is_valid("01JDZ7Q2W8T3M4N5P6R7S8T9VI"));  /* I */
    TEST_ASSERT_FALSE(db_public_id_is_valid("81JDZ7Q2W8T3M4N5P6R7S8T9V0"));  /* > 128 bits */
    TEST_ASSERT_FALSE(db_public_id_is_valid("01jdz7q2w8t3m4n5p6r7s8t9v0"));  /* minúsculas */
    TEST_ASSERT_TRUE(db_public_id_is_valid("01JDZ7Q2W8T3M4N5P6R7S8T9V0"));
}

static void test_now(void)
{
    char t[DB_TIME_LEN];
    db_now(t);
    TEST_ASSERT_EQUAL_INT(20, (int)strlen(t));
    TEST_ASSERT_EQUAL_CHAR('T', t[10]);
    TEST_ASSERT_EQUAL_CHAR('Z', t[19]);
}

static void test_pool(void)
{
    DbPool *pool = db_pool_create(DB_PATH, 2, db_open_for_pool, db_close);
    TEST_ASSERT_NOT_NULL(pool);
    sqlite3 *a, *b, *c;
    TEST_ASSERT_EQUAL_INT(DB_POOL_OK, db_pool_take(pool, &a));
    TEST_ASSERT_EQUAL_INT(DB_POOL_OK, db_pool_take(pool, &b));
    TEST_ASSERT_TRUE(a != b);
    TEST_ASSERT_EQUAL_INT(DB_POOL_EXHAUSTED, db_pool_take(pool, &c));
    /* Transação e statement esquecidos são limpos na devolução. */
    TEST_ASSERT_TRUE(db_begin(a));
    sqlite3_stmt *st;
    sqlite3_prepare_v2(a, "SELECT 1", -1, &st, NULL);
    TEST_ASSERT_EQUAL_INT(SQLITE_ROW, sqlite3_step(st));
    db_pool_give(pool, a);
    TEST_ASSERT_TRUE(sqlite3_get_autocommit(a));
    TEST_ASSERT_FALSE(sqlite3_stmt_busy(st));
    sqlite3_finalize(st);
    TEST_ASSERT_EQUAL_INT(DB_POOL_OK, db_pool_take(pool, &c));
    TEST_ASSERT_EQUAL_PTR(a, c);
    db_pool_give(pool, a);
    db_pool_give(pool, b);
    db_pool_destroy(pool);
    TEST_ASSERT_NULL(db_pool_create(DB_PATH, 0, db_open_for_pool, db_close));
    DbPool *bad = db_pool_create(ALGEDI_TEST_TMP "/nao/existe.db", 1, db_open_for_pool, db_close);
    TEST_ASSERT_EQUAL_INT(DB_POOL_OPEN_FAILED, db_pool_take(bad, &c));
    db_pool_destroy(bad);
}

int main(void)
{
    if (sodium_init() < 0) {
        return 1;
    }
    UNITY_BEGIN();
    RUN_TEST(test_migrate_idempotent);
    RUN_TEST(test_newer_schema_rejected);
    RUN_TEST(test_constraints);
    RUN_TEST(test_failed_migration_rolls_back);
    RUN_TEST(test_public_id);
    RUN_TEST(test_now);
    RUN_TEST(test_pool);
    return UNITY_END();
}
