typedef struct { char *l; char b[8]; } C; typedef int a_[(sizeof(char *) + 1 <= sizeof(((C *)0)->b)) * 2 - 1];
