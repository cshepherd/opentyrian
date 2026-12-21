#include <stdio.h>
typedef struct { int w; } S; typedef struct { int n; S s[151]; } A; extern A t[8]; int g(void) { return sizeof(t->s) / sizeof *(t->s); }
