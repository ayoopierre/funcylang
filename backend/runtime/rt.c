#include "include/funcy_rt.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

#define FUNCYRT_MAX_ALIGN sizeof(max_align_t)

static int _argc;
static char **_argv;

void *funcy_rt_alloc(int64_t size) {
  void *ptr =
      aligned_alloc(FUNCYRT_MAX_ALIGN, ((size_t)size + FUNCYRT_MAX_ALIGN - 1) &
                                           ~(FUNCYRT_MAX_ALIGN - 1));

  if (NULL == ptr) {
    fputs("funcyrt: out of memory", stderr);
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

void funcy_rt_init(int argc, char **argv) {
  _argc = argc;
  _argv = argv;
}

int funcy_rt_shutdown(void) {
  return fflush(stdout) == 0 ? FUNCYRT_EXIT_SUCCESS : FUNCYRT_EXIT_FLUSH_FAILED;
}