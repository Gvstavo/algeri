#include "auth.h"

#include <string.h>

#include <sodium.h>

bool auth_normalize_email(const char *in, char out[AUTH_EMAIL_MAX + 1])
{
    if (in == NULL) {
        return false;
    }
    while (*in == ' ' || *in == '\t') {
        in++;
    }
    size_t len = strlen(in);
    while (len > 0 && (in[len - 1] == ' ' || in[len - 1] == '\t')) {
        len--;
    }
    if (len < 3 || len > AUTH_EMAIL_MAX) {
        return false;
    }
    int ats = 0;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)in[i];
        if (c <= ' ' || c == 0x7F) {
            return false;
        }
        ats += c == '@';
        out[i] = (c >= 'A' && c <= 'Z') ? (char)(c + 32) : (char)c;
    }
    out[len] = '\0';
    const char *at = strchr(out, '@');
    return ats == 1 && at != out && at[1] != '\0';
}

long auth_text_length(const char *s)
{
    long n = 0;
    const unsigned char *p = (const unsigned char *)s;
    while (*p) {
        unsigned char c = *p;
        int extra;
        if (c < 0x80) {
            if (c < 0x20 || c == 0x7F) {
                return -1;
            }
            extra = 0;
        } else if (c >= 0xC2 && c <= 0xDF) {
            extra = 1;
        } else if (c >= 0xE0 && c <= 0xEF) {
            extra = 2;
        } else if (c >= 0xF0 && c <= 0xF4) {
            extra = 3;
        } else {
            return -1;
        }
        for (int i = 1; i <= extra; i++) {
            if ((p[i] & 0xC0) != 0x80) {
                return -1;
            }
        }
        /* Formas longas e substitutos (U+D800..DFFF) são inválidos. */
        if ((c == 0xE0 && p[1] < 0xA0) || (c == 0xED && p[1] > 0x9F) || (c == 0xF0 && p[1] < 0x90) ||
            (c == 0xF4 && p[1] > 0x8F)) {
            return -1;
        }
        p += 1 + extra;
        n++;
    }
    return n;
}

bool auth_hash_password(const AuthParams *p, const char *password, char out[AUTH_HASH_MAX])
{
    return crypto_pwhash_str(out, password, strlen(password), p->opslimit, p->memlimit) == 0;
}

bool auth_verify_password(const char *hash, const char *password)
{
    return crypto_pwhash_str_verify(hash, password, strlen(password)) == 0;
}

bool auth_needs_rehash(const AuthParams *p, const char *hash)
{
    return crypto_pwhash_str_needs_rehash(hash, p->opslimit, p->memlimit) != 0;
}

void auth_new_token(char out[AUTH_TOKEN_TEXT])
{
    unsigned char raw[AUTH_TOKEN_BYTES];
    randombytes_buf(raw, sizeof raw);
    sodium_bin2base64(out, AUTH_TOKEN_TEXT, raw, sizeof raw, sodium_base64_VARIANT_URLSAFE_NO_PADDING);
    sodium_memzero(raw, sizeof raw);
}

bool auth_token_hash(const char *token, unsigned char out[32])
{
    unsigned char raw[AUTH_TOKEN_BYTES];
    size_t len = 0;
    const char *end = NULL;
    if (token == NULL || strlen(token) != AUTH_TOKEN_TEXT - 1 ||
        sodium_base642bin(raw, sizeof raw, token, AUTH_TOKEN_TEXT - 1, NULL, &len, &end,
                          sodium_base64_VARIANT_URLSAFE_NO_PADDING) != 0 ||
        len != sizeof raw || *end != '\0') {
        return false;
    }
    crypto_generichash(out, 32, raw, sizeof raw, NULL, 0);
    sodium_memzero(raw, sizeof raw);
    return true;
}

void auth_attempt_key(const unsigned char server_key[AUTH_KEY_BYTES], const char *kind,
                      const char *email, unsigned char out[32])
{
    crypto_generichash_state st;
    crypto_generichash_init(&st, server_key, AUTH_KEY_BYTES, 32);
    crypto_generichash_update(&st, (const unsigned char *)kind, strlen(kind) + 1); /* com o NUL */
    crypto_generichash_update(&st, (const unsigned char *)email, strlen(email));
    crypto_generichash_final(&st, out, 32);
}

int64_t auth_lock_seconds(int failures, int free_failures)
{
    if (failures < free_failures) {
        return 0;
    }
    int exp = failures - free_failures;
    if (exp >= 10) { /* 2^10 já passa do teto */
        return AUTH_MAX_LOCK_SEC;
    }
    int64_t s = (int64_t)1 << exp;
    return s < AUTH_MAX_LOCK_SEC ? s : AUTH_MAX_LOCK_SEC;
}
