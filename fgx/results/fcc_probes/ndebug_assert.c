#define NDEBUG
#include <assert.h>
int g(int a) { assert(a < 3); return a; }
