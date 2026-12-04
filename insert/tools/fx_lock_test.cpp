#define OP1F_HOST
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include "fx.h"
#include "fx_lowpass.h"
// For each setting: a loud signal, then a normal one; the filter's output level in the second part against an ideal filter's.
int main(){ int bad=0;
 for(int a=0;a<LP_CUT;a+=8) for(int b=0;b<LP_RES;b+=2) for(int amp=0; amp<3; ++amp) {
  i32 st[FX_STATE]={0},d[64],w[64]; double A[3]={0.25,0.9,2.0};
  double f=60*pow(2,a/11.5),Q=.7071*pow(8/.7071,b/10.0),g=tan(M_PI*f/44100),k=1/Q,A1=1/(1+g*(g+k)),A2=g*A1,A3=g*A2,i1=0,i2=0,so=0,si=0;
  for(int n=0;n<1400;n++){ double level = n<700 ? A[amp] : 0.1;
   for(int i=0;i<64;i++){ double x=level*(sin(2*M_PI*110*(n*64+i)/44100)+0.3*sin(2*M_PI*1500*(n*64+i)/44100)); if(x>0.999)x=0.999; if(x<-0.999)x=-0.999; d[i]=(i32)(x*2147483647.0);}
   lowpass_run(st,d,w,a,b);
   for(int i=0;i<64;i++){ double v3=d[i]/2147483648.0-i2,v1=A1*i1+A2*v3,v2=i2+A2*i1+A3*v3; i1=2*v1-i1;i2=2*v2-i2; if(n>1000){so+=pow(w[i]/2147483648.0,2); si+=v2*v2;} } }
  double db=10*log10((so+1e-30)/(si+1e-30)); if(fabs(db)>1){ ++bad; if(bad<15) printf("cut %5d Hz res %2d input x%.2f: after it, output %.1f dB against an ideal filter\n",LP_HZ[a],b,A[amp],db);} }
 printf("settings off by more than 1 dB after a loud passage: %d\n",bad); }
