/** @file test_smoke.c @brief Proves the host test harness runs. */
#include "unity.h"

void setUp(void) {}
void tearDown(void) {}

static void harness_runs(void) { TEST_ASSERT_EQUAL_INT(2, 1 + 1); }

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(harness_runs);
    return UNITY_END();
}
