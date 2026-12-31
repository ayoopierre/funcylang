#include "include/funcy_rt.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

#include <gc.h>

#define FUNCYRT_DEFAULT_CONSTRUCTOR_PRIO 101
#define FUNCYRT_MAX_ALIGN sizeof(max_align_t)
#define FUNCYRT_TENSOR_ALIGN 64U

#include <stdint.h>
#include <stdlib.h>

#define ALLOC_ALIGNED(size, alignment)                                         \
  ((void *)(((uintptr_t)GC_malloc((size) + (alignment) - 1) +                  \
             ((alignment) - 1)) &                                              \
            ~((uintptr_t)(alignment) - 1)))

#define ALLOC_ALIGNED_ATOMIC(size, alignment)                                  \
  ((void *)(((uintptr_t)GC_malloc_atomic((size) + (alignment) - 1) +           \
             ((alignment) - 1)) &                                              \
            ~((uintptr_t)(alignment) - 1)))

static int _argc;
static char **_argv;

void *funcy_rt_alloc(int64_t size) {
  void *ptr = ALLOC_ALIGNED(size, FUNCYRT_MAX_ALIGN);

  if (NULL == ptr) {
    fputs("funcyrt: out of memory", stderr);
    exit(FUNCYRT_EXIT_OOM);
  }

  return ptr;
}

void *funcy_rt_alloc_tensor(int64_t size) {
  void *ptr = ALLOC_ALIGNED_ATOMIC(size, FUNCYRT_TENSOR_ALIGN);

  if (NULL == ptr) {
    fputs("funcyrt: out of memory (tensor)", stderr);
    exit(FUNCYRT_EXIT_OOM);
  }

  return ptr;
}

/* Symbol used to allocate tensors in straight-line tensor code */
void *_mlir_memref_to_llvm_aligned_alloc(int64_t align, int64_t size) {
  void *ptr = ALLOC_ALIGNED_ATOMIC(size, align);

  if (NULL == ptr) {
    fputs("funcyrt: out of memory (tensor)", stderr);
    exit(FUNCYRT_EXIT_OOM);
  }

  return ptr;
}

void funcy_rt_error(const char *msg) {
  fflush(stdout);
  fprintf(stderr, "funcyrt: %s\n", msg);
  exit(FUNCYRT_EXIT_ERR);
}

void funcy_rt_putchar(int8_t c) { putchar((unsigned char)c); }

/* Runs before main, so C hosts do not have to call anything. It must stay in
   this file: the linker drops an object of a static library that nothing refers
   to. */
__attribute__((constructor(FUNCYRT_DEFAULT_CONSTRUCTOR_PRIO))) static void
funcy_rt_start(void) {
  GC_INIT();
}

void funcy_rt_init(int argc, char **argv) {
  _argc = argc;
  _argv = argv;
}

int funcy_rt_shutdown(void) {
  return fflush(stdout) == 0 ? FUNCYRT_EXIT_SUCCESS : FUNCYRT_EXIT_FLUSH_FAILED;
}