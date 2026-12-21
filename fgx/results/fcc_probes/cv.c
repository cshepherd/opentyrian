#define COUNTOF(x) (sizeof(x) / sizeof((x)[0]))
typedef struct { int x; long old_x[20]; } P; P player[2];
int f(void) { return COUNTOF(player->old_x); }
int g(void) { return sizeof(player->old_x); }
