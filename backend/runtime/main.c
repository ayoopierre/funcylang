#include "include/funcy_rt.h"

/* Entry point for headless funcy programs: the compiler emits _lang_start
   (the only external symbol of a funcy module); C hosts link libfuncyrt
   without this library and provide their own main. */
int main(int argc, char **argv) {
  funcy_rt_init(argc, argv);
  (void)_lang_start();
  return funcy_rt_shutdown();
}
