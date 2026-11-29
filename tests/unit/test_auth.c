/* Testes do módulo auth (sem banco nem HTTP). */
#include <string.h>

#include <sodium.h>

#include "auth.h"
#include "unity.h"

void setUp(void) {}
void tearDown(void) {}

static void test_normalize_email(void)
{
    char out[AUTH_EMAIL_MAX + 1];
    TEST_ASSERT_TRUE(auth_normalize_email("  Ana.Silva@Example.COM\t", out));
    TEST_ASSERT_EQUAL_STRING("ana.silva@example.com", out);
    const char *bad[] = {"", "a@", "@b", "ab", "a b@c.d", "a@b@c", "a\x01@b.c", NULL};
    for (int i = 0; bad[i]; i++) {
        TEST_ASSERT_FALSE_MESSAGE(auth_normalize_email(bad[i], out), bad[i]);
    }
    TEST_ASSERT_FALSE(auth_normalize_email(NULL, out));
    char longmail[300];
    memset(longmail, 'a', sizeof longmail);
    memcpy(longmail + 250, "@b.cd", 6);
    TEST_ASSERT_FALSE(auth_normalize_email(longmail, out));
}

static void test_text_length(void)
{
    TEST_ASSERT_EQUAL_INT(5, auth_text_length("Joãoo"));
    TEST_ASSERT_EQUAL_INT(0, auth_text_length(""));
    TEST_ASSERT_EQUAL_INT(-1, auth_text_length("a\nb"));
    TEST_ASSERT_EQUAL_INT(-1, auth_text_length("\xC3"));         /* truncado */
    TEST_ASSERT_EQUAL_INT(-1, auth_text_length("\xC0\xAF"));     /* forma longa */
    TEST_ASSERT_EQUAL_INT(-1, auth_text_length("\xED\xA0\x80")); /* substituto */
}

static void test_password(void)
{
    AuthParams p = {.opslimit = 1, .memlimit = 8u << 20};
    AuthParams q = {.opslimit = 2, .memlimit = 8u << 20};
    char h[AUTH_HASH_MAX];
    TEST_ASSERT_TRUE(auth_hash_password(&p, "senha-longa-1", h));
    TEST_ASSERT_EQUAL_INT(0, strncmp(h, "$argon2id$", 10));
    TEST_ASSERT_TRUE(auth_verify_password(h, "senha-longa-1"));
    TEST_ASSERT_FALSE(auth_verify_password(h, "senha-longa-2"));
    TEST_ASSERT_FALSE(auth_needs_rehash(&p, h));
    TEST_ASSERT_TRUE(auth_needs_rehash(&q, h));
}

static void test_tokens(void)
{
    char a[AUTH_TOKEN_TEXT], b[AUTH_TOKEN_TEXT];
    unsigned char ha[32], hb[32];
    auth_new_token(a);
    auth_new_token(b);
    TEST_ASSERT_EQUAL_INT(43, (int)strlen(a));
    TEST_ASSERT_NOT_EQUAL(0, strcmp(a, b));
    TEST_ASSERT_TRUE(auth_token_hash(a, ha));
    TEST_ASSERT_TRUE(auth_token_hash(b, hb));
    TEST_ASSERT_NOT_EQUAL(0, memcmp(ha, hb, 32));
    TEST_ASSERT_FALSE(auth_token_hash("curto", ha));
    TEST_ASSERT_FALSE(auth_token_hash(NULL, ha));
    char bad[AUTH_TOKEN_TEXT];
    memcpy(bad, a, sizeof bad);
    bad[5] = '+'; /* fora do alfabeto base64url */
    TEST_ASSERT_FALSE(auth_token_hash(bad, ha));
}

static void test_attempt_key_and_lock(void)
{
    unsigned char k1[32] = {1}, k2[32] = {2}, a[32], b[32], c[32];
    auth_attempt_key(k1, "login", "a@b.c", a);
    auth_attempt_key(k1, "register", "a@b.c", b);
    auth_attempt_key(k2, "login", "a@b.c", c);
    TEST_ASSERT_NOT_EQUAL(0, memcmp(a, b, 32));
    TEST_ASSERT_NOT_EQUAL(0, memcmp(a, c, 32));
    TEST_ASSERT_EQUAL_INT64(0, auth_lock_seconds(4, 5));
    TEST_ASSERT_EQUAL_INT64(1, auth_lock_seconds(5, 5));
    TEST_ASSERT_EQUAL_INT64(2, auth_lock_seconds(6, 5));
    TEST_ASSERT_EQUAL_INT64(AUTH_MAX_LOCK_SEC, auth_lock_seconds(100, 5));
    TEST_ASSERT_EQUAL_INT64(AUTH_MAX_LOCK_SEC, auth_lock_seconds(1 << 30, 5));
}

int main(void)
{
    if (sodium_init() < 0) {
        return 1;
    }
    UNITY_BEGIN();
    RUN_TEST(test_normalize_email);
    RUN_TEST(test_text_length);
    RUN_TEST(test_password);
    RUN_TEST(test_tokens);
    RUN_TEST(test_attempt_key_and_lock);
    return UNITY_END();
}
