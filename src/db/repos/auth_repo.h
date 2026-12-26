/*
 * auth_repo: usuários, sessões, tentativas de login e segredos do servidor
 * no data.db. Queries parametrizadas; o chamador cuida da transação quando
 * junta várias operações (ex.: cadastro = usuário + preferências + sessão).
 */
#ifndef ALGEDI_AUTH_REPO_H
#define ALGEDI_AUTH_REPO_H

#include <stdbool.h>
#include <stdint.h>

#include "db.h"

typedef enum {
    REPO_OK = 0,
    REPO_NOT_FOUND,
    REPO_CONFLICT, /* restrição UNIQUE (ex.: e-mail já usado) */
    REPO_ERR_DB,
} RepoStatus;

typedef struct {
    int64_t id;
    char public_id[DB_PUBLIC_ID_LEN + 1];
    char email[255];
    char password_hash[128];
    char display_name[401]; /* até 100 caracteres UTF-8 */
    char created_at[DB_TIME_LEN];
} User;

typedef struct {
    int64_t id;
    int64_t user_id;
    char csrf_token[64];
    int64_t last_seen_at;
} Session;

/* Cria o usuário e a linha de preferências padrão. */
RepoStatus user_create(sqlite3 *db, const char *email, const char *password_hash,
                       const char *display_name, User *out);
RepoStatus user_find_by_email(sqlite3 *db, const char *email, User *out);
RepoStatus user_find_by_id(sqlite3 *db, int64_t id, User *out);
RepoStatus user_set_password_hash(sqlite3 *db, int64_t id, const char *password_hash);

/* Exclui a conta; sessões, preferências, mapas e notas vão em cascata. */
RepoStatus user_delete(sqlite3 *db, int64_t id);

typedef struct {
    char theme[16];
    char chart_theme[8];
    char visual_colors_json[2048];
    char node_type[5];
    char default_parts_json[128];
    char moieties_json[512]; /* "" = padrão */
    bool show_antiscia;
    bool show_contra_antiscia;
} Settings;

/* Sem linha em user_settings, devolve os padrões (REPO_OK). */
RepoStatus settings_get(sqlite3 *db, int64_t user_id, Settings *out);
RepoStatus settings_put(sqlite3 *db, int64_t user_id, const Settings *in);

/* Apaga todas as sessões do usuário (troca de senha). */
RepoStatus session_delete_user(sqlite3 *db, int64_t user_id);

RepoStatus session_create(sqlite3 *db, int64_t user_id, const unsigned char token_hash[32],
                          const char *csrf_token, int64_t now, int64_t expires_at);
/* Sessão válida (não expirada em now) pelo hash do token. */
RepoStatus session_find(sqlite3 *db, const unsigned char token_hash[32], int64_t now, Session *out);
RepoStatus session_touch(sqlite3 *db, int64_t id, int64_t now);
RepoStatus session_delete(sqlite3 *db, int64_t id);
RepoStatus session_purge_expired(sqlite3 *db, int64_t now);

RepoStatus attempt_get(sqlite3 *db, const unsigned char key[32], int *failures, int64_t *locked_until,
                       int64_t *last_failure_at);
RepoStatus attempt_put(sqlite3 *db, const unsigned char key[32], int failures, int64_t now,
                       int64_t locked_until);
RepoStatus attempt_clear(sqlite3 *db, const unsigned char key[32]);
/* Apaga as linhas sem falha desde before e sem bloqueio vigente em now. */
RepoStatus attempt_purge(sqlite3 *db, int64_t before, int64_t now);

/* Segredo de 32 bytes pelo nome, gerado (aleatório) na primeira vez. */
RepoStatus secret_get_or_create(sqlite3 *db, const char *name, unsigned char out[32]);

#endif /* ALGEDI_AUTH_REPO_H */
