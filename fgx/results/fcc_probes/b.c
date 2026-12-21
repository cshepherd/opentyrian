typedef struct { int x; long o[20]; } P; P pl[2]; int f(void) { return sizeof(pl[0].o); }
