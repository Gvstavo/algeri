/* Teste de fumaça: o astro_core liga e devolve uma versão não vazia. */
#include "astro_core.h"
#include "unity.h"

void setUp(void) {}
void tearDown(void) {}

static void test_astro_core_version_not_empty(void)
{
    const char *version = astro_core_version();
    TEST_ASSERT_NOT_NULL(version);
    TEST_ASSERT_TRUE(version[0] != '\0');
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_astro_core_version_not_empty);
    return UNITY_END();
}
