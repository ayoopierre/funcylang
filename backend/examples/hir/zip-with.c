/* Calls the functions of zip-with.hir, prints their results and checks them.
 *
 *   ./funcyc.sh backend/examples/hir/zip-with.hir backend/examples/hir/zip-with.c \
 *       --export-all --no-main --run -o /tmp/zip-with
 *
 *   pick m x y   = if m then x else y
 *   minus x y    = x - y
 *   scaled s x y = s * x - y
 *
 *   select m a b      = zipWith pick m a b                  (three tensors, mixed types)
 *   chain a b c       = zipWith minus (zipWith minus a b) c
 *   scaledMinus s a b = zipWith (scaled s) a b              (function with a captured value)
 *
 * No function is symmetric, so swapped arguments change the result. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* [2, 3] of i1, [2, 3], [2, 3] -> [2, 3] */
const float *select_(const uint8_t *m, const float *a, const float *b) __asm__("select");
const float *chain(const float *a, const float *b, const float *c);   /* all [4] */
const float *scaledMinus(float s, const float *a, const float *b);    /* all [4] */

static int failures;

static void check(const char *name, const float *got, const float *want, int n) {
  printf("%-11s = [", name);
  for (int i = 0; i < n; i++)
    printf(i ? ", %g" : "%g", got[i]);
  puts("]");
  if (memcmp(got, want, n * sizeof *got)) {
    printf("  FAIL: %s\n", name);
    failures++;
  }
}

int main(void) {
  const uint8_t m[6] = {1, 0, 0, 0, 1, 1};
  const float a[6] = {1, 2, 3, 4, 5, 6};
  const float b[6] = {10, 20, 30, 40, 50, 60};
  const float c[4] = {100, 200, 300, 400};

  check("select", select_(m, a, b), (float[]){1, 20, 30, 40, 5, 6}, 6);
  /* a - b - c */
  check("chain", chain(a, b, c), (float[]){-109, -218, -327, -436}, 4);
  /* 3 * a - b */
  check("scaledMinus", scaledMinus(3, a, b), (float[]){-7, -14, -21, -28}, 4);

  puts(failures ? "FAILED" : "all passed");
  return failures != 0;
}
