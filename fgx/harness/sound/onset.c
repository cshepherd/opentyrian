#include <stdio.h>
#include <stdlib.h>
#include <math.h>
int main(int c,char**v){FILE*f=fopen(v[1],"rb");fseek(f,44,0);static short s[1<<25];long n=fread(s,2,1<<25,f);int q=1000;for(long i=0;i+50<n;i+=50){double e=0;for(int j=0;j<50;j++)e+=abs(s[i+j]);e/=50;if(e>30){if(q>=(c>2?atoi(v[2]):60))printf("%.3f\n",i/49716.);q=0;}else q++;}}
