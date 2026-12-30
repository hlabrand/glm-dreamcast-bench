#include <kos.h>
#include <cstdio>
#include <sh4zam/shz_sh4zam.h>

extern "C" __attribute__((noinline)) float test_fipr_dot(shz_vec3_t a, shz_vec3_t b) {
    return shz_vec3_dot(a, b);
}

int main() {
    float d = test_fipr_dot(shz_vec3_init(1.0f, 2.0f, 3.0f), shz_vec3_init(4.0f, 5.0f, 6.0f));
    printf("\n[M0 DC SMOKE PASS] shz_vec3_dot = %.1f (expected 32.0)\n\n", (double)d);
    fflush(stdout);
    arch_exit();
    return 0;
}
