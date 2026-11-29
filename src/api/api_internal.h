/* Partes da api compartilhadas entre api.c (rotas abertas) e api_auth.c. */
#ifndef ALGEDI_API_INTERNAL_H
#define ALGEDI_API_INTERNAL_H

#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <threads.h>

#include "api.h"
#include "auth.h"
#include "astro_core.h"
#include "auth_repo.h"
#include "cJSON.h"
#include "db.h"
#include "tz_resolve.h"

struct Api {
    TzContext tz;
    char geo_db[TZ_DIR_MAX];
    char source_url[512];
    char geo_import_date[16];
    int max_pending;
    atomic_int pending;
    DbPool *geo;  /* conexões só leitura; um slot por thread do servidor */
    DbPool *data; /* data.db; um slot por thread do servidor */
    /* Autenticação. */
    AuthParams params;
    int login_free_failures;
    int64_t login_window_sec;
    atomic_int exporting; /* exportações em andamento (teto: 1) */
    atomic_int hashing; /* Argon2 em andamento (teto: max_pending) */
    int session_days;
    bool secure_cookies;
    unsigned char attempt_key[AUTH_KEY_BYTES];
    char dummy_hash[AUTH_HASH_MAX]; /* para igualar o tempo quando o e-mail não existe */
    mtx_t register_lock;            /* janela do limite global de cadastros */
    int64_t register_window;
    int register_count;
    bool auth_ready; /* register_lock inicializado */
};

/* Respostas. respond assume o JSON (e o libera). */
void respond(ApiResponse *res, int status, cJSON *json);
cJSON *error_object(const char *code, const char *message, cJSON **inner);
void respond_error(ApiResponse *res, int status, const char *code, const char *message);
void respond_field(ApiResponse *res, const char *field, const char *message);
void respond_empty(ApiResponse *res, int status);
bool is_json(const char *content_type);

/* BirthInput lido (docs/api.md). tz.tz_id aponta para tz_id: resolve_birth
   refaz o ponteiro, então a struct pode ser copiada. */
typedef struct {
    TzInput tz;
    char tz_id[TZ_ID_MAX + 1];
    char place_name[801]; /* até 200 caracteres UTF-8 */
    int64_t city_id;      /* 0 = sem cidade */
    ChartInput chart;
} BirthParsed;

/* Partes opcionais (array de ids, OR na máscara) e moieties (as sete, em
   (0, ASTRO_MAX_MOIETY]); false se inválido. Usados por options e Settings. */
bool parse_parts(const cJSON *parts, unsigned *mask);
bool parse_moieties(const cJSON *moi, double out[PLANET_COUNT]);

/* Texto dos enums do fuso ("auto", "tzdata"...) e o inverso. */
const char *tz_mode_id(TzMode m);
bool mode_from(const char *s, TzMode *m);
const char *source_id(TzOffsetSource s);
bool source_from(const char *s, TzOffsetSource *out);

/* Query string: 1 achou, 0 ausente, -1 malformado. */
int query_get(const char *query, const char *key, char *out, size_t out_len);
bool parse_int_strict(const char *s, long min, long max, long *out);

/* Lê o BirthInput; devolve o campo inválido (e o motivo em why) ou NULL. */
const char *parse_birth(const cJSON *root, BirthParsed *b, const char **why);
cJSON *time_json(const TzInput *in, const TzResolution *r);
bool respond_tz_status(ApiResponse *res, TzStatus st, const char *tz_field);
/* Resolve o fuso; responde 4xx/409 e devolve false se não deu um instante. */
bool resolve_birth(Api *api, BirthParsed *b, TzResolution *r, ApiResponse *res);
/* Calcula o mapa (fila limitada); NULL se já respondeu o erro. */
cJSON *compute_chart_json(Api *api, ChartInput *in, int64_t utc_unix, const char *date_field,
                          ApiResponse *res);

/* Exportação (LGPD): mapas com a entrada e notas do usuário, em arrays. */
cJSON *export_charts_json(sqlite3 *db, int64_t user_id);
/* Corpo da exportação: head (objeto JSON serializado) com "notes" acrescentado
   no fim, nota a nota, num só buffer (malloc), ou NULL. */
char *export_body(sqlite3 *db, int64_t user_id, const char *head);

/* Rotas de /api/charts e /api/notes (api_charts.c). */
bool api_data_route(Api *api, const ApiRequest *req, ApiResponse *res);

/* Rotas de /api/auth (api_auth.c). true se a rota existe e foi atendida. */
bool api_auth_route(Api *api, const ApiRequest *req, ApiResponse *res);
/* Configura a autenticação (chave do limitador, hash fictício). */
bool api_auth_init(Api *api, const ApiOptions *o, char *err, size_t err_len);

/*
 * Sessão da requisição, para as rotas com login (7c+). Responde 401 sem
 * sessão válida e 403 csrf_failed em método de escrita sem o X-CSRF-Token
 * certo. true: sessão em *out e a requisição pode seguir.
 */
bool api_require_session(Api *api, sqlite3 *db, const ApiRequest *req, ApiResponse *res, Session *out);

#endif /* ALGEDI_API_INTERNAL_H */
