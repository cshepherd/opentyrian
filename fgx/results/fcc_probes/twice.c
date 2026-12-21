typedef unsigned long size_t;
int f(void) { int s = 0; for (size_t i = 0; i < 4; ++i) s++; for (size_t i = 0; i < 3; ++i) s += i; return s; }
