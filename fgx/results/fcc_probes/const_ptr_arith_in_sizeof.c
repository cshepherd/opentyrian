struct c { char *l; char b[8]; }; int n = sizeof(((struct c *)0)->b);
