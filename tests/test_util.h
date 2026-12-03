/* test_util.h -- minimal test harness + helpers shared by the test programs. */
#ifndef MW_TEST_UTIL_H
#define MW_TEST_UTIL_H

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static int g_checks, g_failed;

#define CHECK(cond, ...) do { g_checks++; if (!(cond)) { g_failed++; \
    printf("  FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define TEST_BEGIN(name) printf("== %s\n", name)
#define TEST_END() do { printf("%s: %d checks, %d failed\n", g_failed ? "FAILED" : "PASSED", \
                         g_checks, g_failed); return g_failed ? 1 : 0; } while (0)

/* ---- deterministic RNG --------------------------------------------------- */
static uint64_t g_rng = 0x9E3779B97F4A7C15ull;
static inline uint32_t rnd32(void)
{
    g_rng ^= g_rng << 13; g_rng ^= g_rng >> 7; g_rng ^= g_rng << 17;
    return (uint32_t)(g_rng >> 16);
}
static inline double rnd_uniform(void) { return (rnd32() + 0.5) / 4294967296.0; }
static inline double rnd_gauss(void)
{
    return sqrt(-2.0 * log(rnd_uniform())) * cos(6.283185307179586 * rnd_uniform());
}

/* ---- ABI probe (tests/abi_probe.asm) ------------------------------------- */
typedef struct { void *fn; uint64_t a1, a2, a3, a4, ret, violated; } abi_call_t;
void mw_abi_probe(abi_call_t *c);

#endif
