/*
 * db: conexões, migrações e utilidades comuns do data.db (decisão 0012).
 *
 * SQLITE_THREADSAFE=2: cada conexão é usada por uma thread de cada vez; o
 * DbPool empresta conexões às threads do servidor. Os repositórios recebem a
 * conexão (e o user_id) do chamador e nunca guardam estado global.
 */
#ifndef ALGEDI_DB_H
#define ALGEDI_DB_H

#include <stdbool.h>
#include <stddef.h>

#include "sqlite3.h"

#define DB_PUBLIC_ID_LEN 26 /* sem o NUL */
#define DB_TIME_LEN 21      /* "2026-11-29T12:00:00Z" + NUL */
#define DB_POOL_MAX 64

/* Abre (e cria, se preciso) o data.db com WAL, busy_timeout, foreign_keys e
   modo defensivo. NULL em erro, com o motivo em err (diagnóstico interno). */
sqlite3 *db_open(const char *path, char *err, size_t err_len);
void db_close(sqlite3 *db);

/* Aplica as migrações pendentes, cada uma numa transação. Falha se o banco
   estiver numa versão mais nova que a deste binário. */
bool db_migrate(sqlite3 *db, char *err, size_t err_len);

/* Como db_migrate, com uma lista explícita (para testes). */
bool db_migrate_list(sqlite3 *db, const char *const *list, int count, char *err, size_t err_len);

/* Versão atual do esquema em *out (0 se nunca migrado); false em erro de
   leitura. db_latest_version: a última que este binário conhece. */
bool db_schema_version(sqlite3 *db, int *out);
int db_latest_version(void);

/* Id público aleatório (128 bits em base32 Crockford, 26 caracteres).
   Exige sodium_init() feito. */
void db_new_public_id(char out[DB_PUBLIC_ID_LEN + 1]);

/* Verdadeiro se o texto tem o formato de um id público (antes de consultar). */
bool db_public_id_is_valid(const char *id);

/* Agora em UTC, no formato das colunas *_at. */
void db_now(char out[DB_TIME_LEN]);

/* Transações: BEGIN IMMEDIATE / COMMIT / ROLLBACK. */
bool db_begin(sqlite3 *db);
/* Transação só de leitura: um snapshot consistente no WAL (fechar com db_rollback). */
bool db_begin_read(sqlite3 *db);
bool db_commit(sqlite3 *db);
void db_rollback(sqlite3 *db);

/* Pool de conexões, abertas sob demanda com open e fechadas com close. O
   tamanho deve ser o número de threads do servidor (cada requisição usa uma
   conexão). Ao devolver, transação esquecida é desfeita e statements em execução
   são resetados (com aviso no stderr). */
typedef sqlite3 *(*DbOpenFn)(const char *path);
typedef void (*DbCloseFn)(sqlite3 *db);
typedef struct DbPool DbPool;

typedef enum {
    DB_POOL_OK = 0,
    DB_POOL_EXHAUSTED,   /* nenhum slot livre */
    DB_POOL_OPEN_FAILED, /* a conexão não abriu */
} DbPoolStatus;

DbPool *db_pool_create(const char *path, int size, DbOpenFn open, DbCloseFn close);
void db_pool_destroy(DbPool *pool);
DbPoolStatus db_pool_take(DbPool *pool, sqlite3 **out);
void db_pool_give(DbPool *pool, sqlite3 *db);

/* Abertura padrão do data.db para o pool (sem migrar). */
sqlite3 *db_open_for_pool(const char *path);

#endif /* ALGEDI_DB_H */
