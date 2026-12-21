static const char *const t[] = { "a", "b", "c" };
int n(void) { return sizeof(t) / sizeof(*t); }
int m(void) { return sizeof(t); }
int k(void) { return sizeof(*t); }
