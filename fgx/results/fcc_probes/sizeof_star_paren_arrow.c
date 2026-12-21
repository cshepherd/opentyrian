typedef struct { int x; int old_x[20]; } P; P player[2]; int f(void) { return sizeof *(player->old_x); }
