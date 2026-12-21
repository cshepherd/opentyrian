typedef struct { int x; int old_x[20]; } P; P pl; int f(void) { return sizeof(pl.old_x); }
