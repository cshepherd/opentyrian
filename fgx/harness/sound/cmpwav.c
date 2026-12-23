#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#define N 2048
#define M 36
static float *rd(const char*n,long*c){FILE*f=fopen(n,"rb");int h[11];fread(h,4,11,f);long k=h[10]/2;short*s=malloc(k*2);fread(s,2,k,f);fclose(f);float*x=malloc(k*4);for(long i=0;i<k;i++)x[i]=s[i];free(s);*c=k;return x;}
static void fft(double*r,double*i,int n){for(int a=1,b=0;a<n;a++){int k=n>>1;for(;b&k;k>>=1)b^=k;b^=k;if(a<b){double t=r[a];r[a]=r[b];r[b]=t;t=i[a];i[a]=i[b];i[b]=t;}}
 for(int l=2;l<=n;l<<=1){double an=-2*M_PI/l;for(int s=0;s<n;s+=l)for(int k=0;k<l/2;k++){double c=cos(an*k),d=sin(an*k);int p=s+k,q=p+l/2;double x=r[q]*c-i[q]*d,y=r[q]*d+i[q]*c;r[q]=r[p]-x;i[q]=i[p]-y;r[p]+=x;i[p]+=y;}}}
static void mel(float*x,long at,double*o){static double r[N],im[N];for(int i=0;i<N;i++){r[i]=x[at+i]*(.5-.5*cos(2*M_PI*i/N));im[i]=0;}fft(r,im,N);for(int b=0;b<M;b++)o[b]=1;for(int k=2;k<N/2;k++){double f=k*49716./N;if(f>13000)break;double m=2595*log10(1+f/700);int b=(int)(m/3300*M);if(b>=M)continue;o[b]+=(r[k]*r[k]+im[k]*im[k])/N;}}
int main(int ac,char**av){long a,b;float*x=rd(av[1],&a),*y=rd(av[2],&b);if(b<a)a=b;double e=0,n=0,bias=0,band[M]={0},bn[M]={0};
 for(long t=0;t+N<a;t+=1024){double p[M],q[M];mel(x,t,p);mel(y,t,q);double mx=0;for(int i=0;i<M;i++)if(p[i]>mx)mx=p[i];if(mx<1e4)continue;for(int i=0;i<M;i++){if(p[i]<mx*1e-4&&q[i]<mx*1e-4)continue;double P=10*log10(fmax(p[i],mx*1e-4)),Q=10*log10(fmax(q[i],mx*1e-4));double w=1;e+=w*fabs(P-Q);bias+=Q-P;band[i]+=Q-P;bn[i]++;n+=w;}}
 printf("%s mean |dB| %.2f bias %.2f  bands:",av[1],e/n,bias/n);for(int i=0;i<M;i+=3)printf(" %.0f",(band[i]+band[i+1]+band[i+2])/(bn[i]+bn[i+1]+bn[i+2]+1e-9));puts("");}
