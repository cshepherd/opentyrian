typedef struct { int x; int old_x[20]; } P; int f(P *p) { return sizeof(p->old_x) / sizeof(*p->old_x); }
