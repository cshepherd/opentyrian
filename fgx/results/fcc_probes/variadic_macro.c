#define L(...) f(__VA_ARGS__)
int f(); int g(void) { return L(1, 2); }
