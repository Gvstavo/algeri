/*
 * data_repo: mapas e notas do usuário. Toda função recebe o user_id da
 * sessão e filtra por ele: recurso de outro usuário é REPO_NOT_FOUND (a API
 * responde 404). Ids públicos na interface; o id sequencial fica aqui.
 */
#ifndef ALGEDI_DATA_REPO_H
#define ALGEDI_DATA_REPO_H

#include <stdbool.h>
#include <stdint.h>

#include "auth_repo.h"
#include "db.h"

#define DATA_CURSOR_LEN (DB_TIME_LEN - 1 + 1 + DB_PUBLIC_ID_LEN) /* "<updated_at>_<id>" */

/* Entrada salva de um mapa (BirthInput + fuso resolvido). */
typedef struct {
    char public_id[DB_PUBLIC_ID_LEN + 1];
    char name[801];
    char birth_local[20]; /* "1990-05-15T10:30:00" */
    int64_t city_id;      /* 0 = sem cidade */
    char place_name[801];
    double latitude, longitude;
    char tz_id[65];
    char time_mode[9];
    int fold_choice;      /* -1 = nenhum */
    bool has_manual_offset;
    int manual_offset_sec;
    char node_type[5];
    char parts_json[128];    /* ["eros", ...] */
    char moieties_json[512]; /* "" = padrão */
    int utc_offset_sec;
    char offset_source[7];
    bool is_dst;
    char tzdata_version[16];
    char created_at[DB_TIME_LEN];
    char updated_at[DB_TIME_LEN];
} ChartRecord;

typedef struct {
    char public_id[DB_PUBLIC_ID_LEN + 1];
    char chart_public_id[DB_PUBLIC_ID_LEN + 1]; /* "" = nota geral */
    char title[801];
    char *body_md; /* malloc; liberar com note_record_free */
    char created_at[DB_TIME_LEN];
    char updated_at[DB_TIME_LEN];
} NoteRecord;

/* Cursor "<updated_at>_<public_id>" bem formado (antes de ir ao SQL). */
bool data_cursor_is_valid(const char *cursor);

RepoStatus chart_count(sqlite3 *db, int64_t user_id, int *count);
/* Cria (rec->public_id e datas são preenchidos) ou atualiza pelo public_id. */
RepoStatus chart_insert(sqlite3 *db, int64_t user_id, ChartRecord *rec);
RepoStatus chart_update(sqlite3 *db, int64_t user_id, ChartRecord *rec);
RepoStatus chart_get(sqlite3 *db, int64_t user_id, const char *public_id, ChartRecord *out);
RepoStatus chart_delete(sqlite3 *db, int64_t user_id, const char *public_id);
/* Lista por updated_at decrescente; q filtra o nome (literal; NULL = todos);
   cursor = depois de qual item (NULL = do início); limit -1 = todos. cb
   recebe cada item. */
typedef bool (*ChartListFn)(void *ctx, const ChartRecord *rec);
RepoStatus chart_list(sqlite3 *db, int64_t user_id, const char *q, const char *cursor, int limit,
                      ChartListFn cb, void *ctx);

typedef enum { NOTES_ALL, NOTES_GENERAL, NOTES_OF_CHART } NoteFilter;

RepoStatus note_count(sqlite3 *db, int64_t user_id, int *count);
/* chart_public_id "" = nota geral; mapa inexistente ou alheio: NOT_FOUND. */
RepoStatus note_insert(sqlite3 *db, int64_t user_id, const char *chart_public_id, const char *title,
                       const char *body_md, NoteRecord *out);
RepoStatus note_update(sqlite3 *db, int64_t user_id, const char *public_id, const char *title,
                       const char *body_md, NoteRecord *out);
RepoStatus note_get(sqlite3 *db, int64_t user_id, const char *public_id, NoteRecord *out);
RepoStatus note_delete(sqlite3 *db, int64_t user_id, const char *public_id);
typedef bool (*NoteListFn)(void *ctx, const NoteRecord *rec);
/* Como chart_list: cursor = depois de qual item (NULL = do início); limit -1 = todos. */
RepoStatus note_list(sqlite3 *db, int64_t user_id, NoteFilter filter, const char *chart_public_id,
                     const char *cursor, int limit, NoteListFn cb, void *ctx);
void note_record_free(NoteRecord *rec);

#endif /* ALGEDI_DATA_REPO_H */
