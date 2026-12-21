#include <stdio.h>
#include <stdint.h>
typedef struct { FILE *f; int error; } File;
static inline void fileReadU8Array(File *file, uint8_t *values, size_t count) { for (size_t i = 0; i < count; ++i) values[i] = 0; }
