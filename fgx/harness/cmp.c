/* cmp FRAMES PNGRAW out.ppm: which desktop tick is this card picture, and what differs.
 * PNGRAW: 1280x720x3 RGB.  FRAMES: records of 768 + 64000. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define R (768+64000L)
static unsigned char s[1280*720*3], want[64000][3], rec[R];
int main(int c,char**v){ FILE*f=fopen(v[2],"rb"); if(!f||fread(s,1,sizeof s,f)!=sizeof s) return 1; fclose(f);
 long outside=0; for(int y=0;y<720;y++)for(int x=0;x<1280;x++){int in=x>=320&&x<960&&y>=160&&y<560; unsigned char*p=s+(y*1280+x)*3; if(!in&&(p[0]|p[1]|p[2]))outside++; if(in&&!(x&1)&&!(y&1)) memcpy(want[((y-160)/2)*320+(x-320)/2],p,3);} 
 f=fopen(v[1],"rb"); if(!f) return 1; long best=-1,bn=1<<30,n=0; 
 while(fread(rec,1,R,f)==R){ unsigned char pal[256][3]; for(int i=0;i<256;i++)for(int k=0;k<3;k++)pal[i][k]=(rec[i*3+k]>>4)*17; long d=0; for(int i=0;i<64000&&d<bn;i++) d+=memcmp(pal[rec[768+i]],want[i],3)!=0; if(d<bn){bn=d;best=n;} n++; }
 fseek(f,best*R,SEEK_SET); fread(rec,1,R,f); long play=0,hud=0; int x0=999,y0=999,x1=-1,y1=-1; FILE*o=c>3?fopen(v[3],"wb"):0; if(o)fprintf(o,"P6 960 200 255\n");
 static unsigned char line[960*3]; 
 for(int y=0;y<200;y++){ for(int x=0;x<320;x++){ unsigned char*q=rec+rec[768+y*320+x]*3,e[3]; for(int k=0;k<3;k++)e[k]=(q[k]>>4)*17; unsigned char*w=want[y*320+x]; int bad=memcmp(e,w,3)!=0; if(bad){ if(x<264&&y<184)play++; else hud++; if(x<x0)x0=x; if(x>x1)x1=x; if(y<y0)y0=y; if(y>y1)y1=y; } memcpy(line+x*3,e,3); memcpy(line+960+x*3,w,3); memset(line+1920+x*3,bad?255:0,3);} if(o)fwrite(line,1,sizeof line,o);} 
 printf("tick %ld/%ld playfield %ld hud %ld outside %ld box %d,%d-%d,%d\n",best,n,play,hud,outside,x0,y0,x1,y1); return 0; }
