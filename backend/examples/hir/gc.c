/* Checks the garbage collector from the outside, with the functions of gc.hir:
 *
 *   1. Garbage is freed: the program allocates over 1 GiB, but its peak memory
 *      use stays below PEAK_LIMIT_MIB.
 *   2. Live data survives: values made before all that work are still correct.
 *
 *   build n xs = if n == 0 then xs else build (n - 1) (Cons n xs)
 *   sum xs     = match xs { Nil -> 0, Cons y ys -> y + sum ys }
 *   numbers n  = build n Nil                -- [1, 2, ..., n]
 *   table      = numbers 1000               -- CAF
 *   sumTable   = sum table
 *   half       = [[0.5, 0, 0, 0], ...]      -- CAF, 0.5 on the diagonal
 *   step x     = (x + x) * half             -- equals x, needs a temporary tensor
 *   box x      = Cons (step x) Nil
 *   unbox b    = match b { Cons x _ -> x, Nil -> error }
 *   plus x y   = x + y
 *   adder x    = plus (step x)              -- closure
 *   apply f x  = f x */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/resource.h>

#include "funcy_rt.h"

#define SIZE (4096 * 4) /* elements of a tensor, 64 KiB */
#define PEAK_LIMIT_MIB 64

funcy_pack numbers(int32_t n);
int32_t sum(funcy_pack xs);
int32_t sumTable(void);
const float *step(const float *x);
funcy_pack box(const float *x);
const float *unbox(funcy_pack b);
funcy_closure adder(const float *x);
const float *apply(funcy_closure f, const float *x);

static int failures;

static void check(int ok, const char *what) {
  printf("  %-4s  %s\n", ok ? "ok" : "FAIL", what);
  failures += !ok;
}

static long peak_mib(void) {
  struct rusage usage;
  getrusage(RUSAGE_SELF, &usage);
  return usage.ru_maxrss / 1024; /* Linux reports KiB */
}

/* Is y equal to factor * x? */
static int equals(const float *y, float factor, const float *x) {
  for (int i = 0; i < SIZE; i++)
    if (y[i] != factor * x[i])
      return 0;
  return 1;
}

int main(void) {
  static float x[SIZE];
  for (int i = 0; i < SIZE; i++)
    x[i] = (float)(i % 1000);

  /* Live data. Each tensor below can only be reached through its pack or
   * closure, and the table only through a global variable. */
  funcy_pack list = numbers(1000);
  funcy_pack boxed = box(x);
  funcy_closure add_x = adder(x);
  int table_before = sumTable() == 500500;

  /* Garbage: 10 million list cells of at least 24 bytes. */
  int lists_ok = 1;
  for (int i = 0; i < 100000; i++)
    lists_ok &= sum(numbers(100)) == 5050;
  long peak_lists = peak_mib();

  /* Garbage: 8000 results and 8000 temporaries of 64 KiB, 1000 MiB together. */
  int tensors_ok = 1;
  for (int i = 0; i < 8000; i++)
    tensors_ok &= step(x)[SIZE - 1] == x[SIZE - 1];
  long peak_tensors = peak_mib();

  printf("garbage is freed (limit %d MiB)\n", PEAK_LIMIT_MIB);
  printf("  peak memory: %ld MiB after the lists, %ld MiB after the tensors\n",
         peak_lists, peak_tensors);
  check(peak_lists < PEAK_LIMIT_MIB, "lists");
  check(peak_tensors < PEAK_LIMIT_MIB, "tensors");

  printf("results are correct\n");
  check(lists_ok, "lists");
  check(tensors_ok, "tensors");

  printf("live data survives\n");
  check(sum(list) == 500500, "list on the stack");
  check(equals(unbox(boxed), 1, x), "tensor in a pack");
  check(equals(apply(add_x, x), 2, x), "tensor in a closure");
  check(table_before && sumTable() == 500500, "list in a CAF");

  if (failures == 0)
    printf("all passed\n");
  return failures != 0;
}
