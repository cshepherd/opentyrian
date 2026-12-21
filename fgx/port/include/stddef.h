/* FGX: not (yet) in the FGX toolchain's headers */
#include <stdio.h>
#ifndef offsetof
#define offsetof(t,m) ((size_t)&((t *)0)->m)
#endif
typedef long ptrdiff_t;
