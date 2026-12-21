typedef struct { int x; long o[20]; } P; P *pp; int f(void) { return sizeof(pp->o[0]); }
