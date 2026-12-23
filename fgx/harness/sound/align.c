/* align REF X FROM: where in X (from second FROM) does REF start?  By loudness, 5 ms at a time. */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
static float *rd(const char*n,long*c){FILE*f=fopen(n,"rb");int h[11];fread(h,4,11,f);fseek(f,44,0);static short s[1<<26];long k=fread(s,2,1<<26,f);fclose(f);float*x=malloc(k*4);for(long i=0;i<k;i++)x[i]=s[i];*c=k;return x;}
int main(int ac,char**av){long a,b;float*x=rd(av[1],&a),*y=rd(av[2],&b);int H=248;long f=atof(av[3])*49716/H,n=a/H<4000?a/H:4000,m=b/H;double*p=malloc(n*8),*q=malloc(m*8);
 for(long i=0;i<n;i++){double e=0;for(int j=0;j<H;j++)e+=x[i*H+j]*x[i*H+j];p[i]=log(e+1e3);}for(long i=0;i<m;i++){double e=0;for(int j=0;j<H;j++)e+=y[i*H+j]*y[i*H+j];q[i]=log(e+1e3);}
 double best=-9;long at=0;for(long o=f;o+n/2<m&&o<f+6000;o++){double sx=0,sy=0,xx=0,yy=0,xy=0;long k=0;for(long i=0;i<n&&o+i<m;i++){sx+=p[i];sy+=q[o+i];xx+=p[i]*p[i];yy+=q[o+i]*q[o+i];xy+=p[i]*q[o+i];k++;}double r=(xy/k-sx/k*sy/k)/sqrt((xx/k-sx/k*sx/k)*(yy/k-sy/k*sy/k)+1e-9);if(r>best)best=r,at=o;}
 fprintf(stderr,"%ld %ld ",a,b);printf("%.4f %.3f\n",at*(double)H/49716,best);}
