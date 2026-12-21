#define COUNTOF(x) (sizeof(x) / sizeof *(x))
typedef struct { int x; int old_x[20]; } P; P player[2]; int f(void) { return COUNTOF(player->old_x); }
