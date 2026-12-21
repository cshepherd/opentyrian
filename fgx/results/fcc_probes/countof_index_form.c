#define COUNTOF(x) (sizeof(x) / sizeof((x)[0]))
typedef unsigned int uint; typedef struct { int x; int old_x[20]; } P; P player[2]; void f(int i) { for (uint j = 0; j < COUNTOF(player->old_x); ++j) player[i].old_x[j] = 0; }
