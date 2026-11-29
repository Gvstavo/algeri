/*
 * config: leitura do arquivo .ini (inih). Caminhos relativos são resolvidos
 * a partir da raiz do projeto, que o chamador informa (absoluta).
 */
#ifndef ALGEDI_CONFIG_H
#define ALGEDI_CONFIG_H

#include <stdbool.h>
#include <stddef.h>

#define CONFIG_PATH_MAX 1024
#define CONFIG_HOST_MAX 64
#define CONFIG_URL_MAX 512

typedef enum { APP_MODE_DEV = 0, APP_MODE_PROD } AppMode;

typedef struct {
    AppMode mode;
    char host[CONFIG_HOST_MAX];
    int port;
    bool serve_static;

    /* Absolutos (raiz + valor do .ini, se relativo). */
    char ephe[CONFIG_PATH_MAX];
    char zoneinfo[CONFIG_PATH_MAX];
    char static_dir[CONFIG_PATH_MAX];
    char data_db[CONFIG_PATH_MAX];
    char geo_db[CONFIG_PATH_MAX];

    int session_days;
    int argon2_opslimit;
    int argon2_memlimit_mb;
    int login_max_failures;
    int login_window_minutes;

    char log_level[8];               /* debug | info | warn | error */
    char source_url[CONFIG_URL_MAX]; /* vazio se o .ini traz "TODO" */
} AppConfig;

/*
 * Lê path e preenche out. root é a raiz do projeto (absoluta). Chave
 * desconhecida, valor fora da faixa ou seção ausente é erro (err em pt-BR,
 * diagnóstico para o operador).
 */
bool config_load(const char *path, const char *root, AppConfig *out, char *err, size_t err_len);

#endif /* ALGEDI_CONFIG_H */
