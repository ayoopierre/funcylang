/* Calls the functions of kernels.mlir as C functions and checks the values,
 * that no argument was modified, and that new buffers are 64-byte aligned. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define N 8
typedef const float *vec;

vec t_axpy(vec a, vec b);
vec t_id(vec a);
void *t_two(vec a);
vec t_unpack(void *p);
vec t_repeat(int32_t n, vec t, vec w);
vec t_closure(vec a, vec b);
vec t_caf(vec a);
vec t_matmul(vec a, vec b);
const uint8_t *t_positive(vec a);

static const float A0[N] = {1, -2, 3, 4, 5, 6, 7, 8};
static const float B0[N] = {2, 2, 2, 2, 0.5f, 1, 1, 3};
static float a[N], b[N];
static int failures;

static void check(int ok, const char *test, const char *what) {
  if (ok)
    return;
  printf("FAIL %s: %s\n", test, what);
  failures++;
}

static int aligned(const void *p) { return (uintptr_t)p % 64 == 0; }

static void inputs_intact(const char *test) {
  check(!memcmp(a, A0, sizeof a) && !memcmp(b, B0, sizeof b), test,
        "an argument was modified");
}

/* All expected values are exact in binary floating point */
#define CHECK_VEC(test, r, expr)                                               \
  do {                                                                         \
    for (int i = 0; i < N; i++)                                                \
      check((r)[i] == (float)(expr), test, "wrong value");                     \
    check(aligned(r), test, "result not 64-byte aligned");                     \
    inputs_intact(test);                                                       \
  } while (0)

int main(void) {
  memcpy(a, A0, sizeof a);
  memcpy(b, B0, sizeof b);

  vec r = t_axpy(a, b);
  CHECK_VEC("axpy", r, A0[i] * B0[i] + B0[i]);

  /* passing a tensor through returns the same pointer, nothing is copied */
  check(t_id(a) == a, "id", "returned a copy");

  vec d = t_unpack(t_two(a));
  CHECK_VEC("two results in a pack", d, 2 * A0[i] - 2 * A0[i] * A0[i]);

  vec p3 = t_repeat(3, a, b);
  CHECK_VEC("repeat 3", p3, A0[i] * B0[i] * B0[i] * B0[i]);
  check(t_repeat(0, a, b) == a, "repeat 0", "returned a copy");

  vec k = t_closure(a, b);
  CHECK_VEC("closure", k, A0[i] * B0[i] + B0[i]);

  vec c1 = t_caf(a), c2 = t_caf(a);
  CHECK_VEC("caf", c1, A0[i] + 1);
  CHECK_VEC("caf, second use", c2, A0[i] + 1);

  const uint8_t *s = t_positive(a);
  for (int i = 0; i < N; i++)
    check(s[i] == (A0[i] > 0), "bool tensor", "wrong value");
  inputs_intact("bool tensor");

  const float m1[6] = {1, 2, 3, 4, 5, 6}, m2[6] = {7, 8, 9, 10, 11, 12};
  const float expected[4] = {58, 64, 139, 154};
  vec m = t_matmul(m1, m2);
  check(!memcmp(m, expected, sizeof expected), "matmul", "wrong value");

  /* earlier results must have survived all later calls */
  CHECK_VEC("axpy, read again at the end", r, A0[i] * B0[i] + B0[i]);

  puts(failures ? "FAILED" : "all passed");
  return failures != 0;
}
