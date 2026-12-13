#include "harness.h"

int g_checks;
int g_failures;

void test_platform(void);
void test_config(void);
void test_identity(void);
void test_roster(void);
void test_outbox(void);
void test_history(void);
void test_attendance(void);
void test_protocol(void);
void test_audio(void);
void test_manifest(void);

static const struct {
    const char *name;
    void (*run)(void);
} k_suites[] = {
    {"platform", test_platform},
    {"config", test_config},
    {"identity", test_identity},
    {"roster", test_roster},
    {"outbox", test_outbox},
    {"history", test_history},
    {"attendance", test_attendance},
    {"protocol", test_protocol},
    {"audio", test_audio},
    {"manifest", test_manifest},
};

int main(int argc, char **argv)
{
    const char *only = argc > 1 ? argv[1] : NULL;
    int failed_suites = 0;
    for (size_t i = 0; i < sizeof(k_suites) / sizeof(k_suites[0]); i++) {
        if (only != NULL && strcmp(only, k_suites[i].name) != 0) continue;
        const int before = g_failures;
        k_suites[i].run();
        const bool ok = g_failures == before;
        if (!ok) failed_suites++;
        printf("%-10s %s\n", k_suites[i].name, ok ? "PASS" : "FAIL");
    }
    printf("%d checks, %d failed\n", g_checks, g_failures);
    return failed_suites == 0 ? 0 : 1;
}
