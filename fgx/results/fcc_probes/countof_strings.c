static const char *const topicName[] = { "a", "b", "c", "d", "e", "f", "g" }; int f(void) { int w[sizeof(topicName) / sizeof(*topicName) - 1] = { 0 }; return w[0] + sizeof(topicName); }
