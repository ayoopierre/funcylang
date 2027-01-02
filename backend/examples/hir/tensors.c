/* Calls the functions of tensors.hir, prints their results and checks them.
 *
 *   ./funcyc.sh backend/examples/hir/tensors.hir backend/examples/hir/tensors.c \
 *       --export-all --no-main --run -o /tmp/tensors
 *
 *   weights = [[1, -2, 3], [4, 5, -6]]
 *   relu v  = if v > 0 then v else 0
 *   layer x = map relu (weights * x + [[10], [20]])
 *   score x = fold plus 0 (layer x .* layer x)
 *   mask x  = (x > [[0], [0], [0]]) && [[true], [false], [true]]
 *   ids     = [10, 20, 30]
 *   matvec v = weights * v   (matrix times vector)
 *   vecmat v = v * weights   (vector times matrix)
 *
 * A tensor is passed as a pointer to its elements, in row-major order. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

const float *layer(const float *x); /* [3, 1] -> [2, 1] */
float score(const float *x);        /* [3, 1] -> scalar */
const uint8_t *mask(const float *x); /* [3, 1] -> [3, 1] of i1 */
const int32_t *ids(void);           /* [3] */
const float *matvec(const float *v); /* [3] -> [2] */
const float *vecmat(const float *v); /* [2] -> [3] */

static int failures;

static void check(int ok, const char *what) {
  if (!ok) {
    printf("  FAIL: %s\n", what);
    failures++;
  }
}

static int aligned(const void *p) { return (uintptr_t)p % 64 == 0; }

static void run(const float x0[3], const float want_layer[2], float want_score,
                const uint8_t want_mask[3]) {
  float x[3];
  memcpy(x, x0, sizeof x);
  printf("x       = [[%g], [%g], [%g]]\n", x[0], x[1], x[2]);

  const float *l = layer(x);
  printf("layer x = [[%g], [%g]]\n", l[0], l[1]);
  check(l[0] == want_layer[0] && l[1] == want_layer[1], "layer");
  check(aligned(l), "layer: result is not 64-byte aligned");

  float s = score(x);
  printf("score x = %g\n", s);
  check(s == want_score, "score");

  const uint8_t *m = mask(x);
  printf("mask x  = [[%d], [%d], [%d]]\n", m[0], m[1], m[2]);
  check(!memcmp(m, want_mask, 3), "mask");
  check(aligned(m), "mask: result is not 64-byte aligned");

  check(!memcmp(x, x0, sizeof x), "the argument was modified");
}

/* Calls f twice, so a result that depends on the previous call is noticed. */
static void run_product(const char *name, const float *(*f)(const float *),
                        const float *v, const float *want, int n) {
  for (int call = 0; call < 2; call++) {
    const float *r = f(v);
    printf("%s  = [", name);
    for (int i = 0; i < n; i++)
      printf(i ? ", %g" : "%g", r[i]);
    puts("]");
    check(!memcmp(r, want, n * sizeof *r), name);
    check(aligned(r), "product: result is not 64-byte aligned");
  }
}

int main(void) {
  /* weights * x + b = [2 + 10, 3 + 20] */
  run((float[]){1, 1, 1}, (float[]){12, 23}, 673, (uint8_t[]){1, 0, 1});
  /* [-16 + 10, 24 + 20]: relu cuts the first element */
  run((float[]){-2, 4, -2}, (float[]){0, 44}, 1936, (uint8_t[]){0, 0, 0});
  /* the first input again: the literals must not have changed */
  run((float[]){1, 1, 1}, (float[]){12, 23}, 673, (uint8_t[]){1, 0, 1});

  const int32_t *a = ids(), *b = ids();
  printf("ids     = [%d, %d, %d]\n", a[0], a[1], a[2]);
  check(a[0] == 10 && a[1] == 20 && a[2] == 30, "ids");
  check(!memcmp(a, b, 3 * sizeof *a), "ids: second call differs");
  check(aligned(a), "ids: result is not 64-byte aligned");

  /* [1 - 4 + 9, 4 + 10 - 18] */
  run_product("matvec", matvec, (float[]){1, 2, 3}, (float[]){6, -4}, 2);
  /* [1 + 8, -2 + 10, 3 - 12] */
  run_product("vecmat", vecmat, (float[]){1, 2}, (float[]){9, 8, -9}, 3);

  puts(failures ? "FAILED" : "all passed");
  return failures != 0;
}
