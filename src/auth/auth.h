/*
 * auth: criptografia e regras de conta, sem SQL nem HTTP (decisão 0013).
 * Senhas Argon2id (libsodium), tokens de sessão aleatórios de 32 bytes (o
 * banco guarda só o hash), token CSRF por sessão e a política do limitador.
 * Exige sodium_init() feito.
 */
#ifndef ALGEDI_AUTH_H
#define ALGEDI_AUTH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define AUTH_EMAIL_MAX 254
#define AUTH_PASSWORD_MIN 10
#define AUTH_PASSWORD_MAX 256
#define AUTH_NAME_MAX 100
#define AUTH_HASH_MAX 128      /* crypto_pwhash_STRBYTES */
#define AUTH_TOKEN_BYTES 32
#define AUTH_TOKEN_TEXT 44     /* base64url sem padding (43) + NUL */
#define AUTH_KEY_BYTES 32
/* Teto da espera crescente. */
#define AUTH_MAX_LOCK_SEC (15 * 60)

typedef struct {
    unsigned long long opslimit;
    size_t memlimit; /* bytes */
} AuthParams;

/* Normaliza (sem espaços nas pontas, minúsculas ASCII) e valida o formato
   básico (um '@', sem espaços nem controles, até 254 bytes). */
bool auth_normalize_email(const char *in, char out[AUTH_EMAIL_MAX + 1]);

/* Tamanho em caracteres (code points), conferindo UTF-8 válido e sem
   caracteres de controle; -1 se inválido. */
long auth_text_length(const char *s);

/* Hash Argon2id com os parâmetros dados; false sem memória. */
bool auth_hash_password(const AuthParams *p, const char *password, char out[AUTH_HASH_MAX]);
bool auth_verify_password(const char *hash, const char *password);
/* Verdadeiro se o hash foi feito com outros parâmetros (refazer no login). */
bool auth_needs_rehash(const AuthParams *p, const char *hash);

/* Token aleatório em base64url (cookie de sessão ou CSRF). */
void auth_new_token(char out[AUTH_TOKEN_TEXT]);
/* Hash (BLAKE2b, 32 bytes) do token do cookie; false se o texto não tem o
   formato de um token. */
bool auth_token_hash(const char *token, unsigned char out[32]);

/* Chave do limitador: hash com a chave do servidor de tipo + e-mail. */
void auth_attempt_key(const unsigned char server_key[AUTH_KEY_BYTES], const char *kind,
                      const char *email, unsigned char out[32]);

/* Espera, em segundos, depois da n-ésima falha seguida: 0 nas primeiras
   free_failures − 1; depois 1 s, 2 s, 4 s... até AUTH_MAX_LOCK_SEC. */
int64_t auth_lock_seconds(int failures, int free_failures);

#endif /* ALGEDI_AUTH_H */
