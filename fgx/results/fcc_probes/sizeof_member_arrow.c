typedef struct { int x; int old_x[20]; } P; P pl[2]; int f(P *p) { return sizeof p->old_x / sizeof *p->old_x; }
