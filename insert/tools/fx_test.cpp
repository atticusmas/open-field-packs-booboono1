#define OP1F_HOST
#include <cstdio>
#include <initializer_list>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include "fx.h"
#include "fx_lowpass.h"
#include "fx_level.h"
int main(){ double worst=0; int wa=0,wb=0;
 for(int a=0;a<LP_CUT;a+=3)for(int b=0;b<LP_RES;b++){ i32 st[FX_STATE]={0}; double f=60*pow(2,a/11.5),Q=.7071*pow(8/.7071,b/10.0),g=tan(M_PI*f/44100),k=1/Q,A1=1/(1+g*(g+k)),A2=g*A1,A3=g*A2,i1=0,i2=0,e=0,r=0; srand(1);
  for(int n=0;n<700;n++){ i32 d[64],w[64]; for(int i=0;i<64;i++) d[i]=((rand()<<1)^rand())>>3<<0; for(int i=0;i<64;i++) d[i]>>=2; lowpass_run(st,d,w,a,b);
   for(int i=0;i<64;i++){ double v3=d[i]-i2,v1=A1*i1+A2*v3,v2=i2+A2*i1+A3*v3; i1=2*v1-i1;i2=2*v2-i2; if(n>100){e+=(w[i]-v2)*(w[i]-v2); r+=v2*v2;} } }
  double db=10*log10(e/(70e0*700*64)+1e-30)-186.6+10*log10(1.17); if(worst==0||db>worst){worst=db;wa=a;wb=b;} }
 printf("filter vs double model: worst %.1f dB at cut %d res %d\n",worst,wa,wb);
 for(int a: {20,60,96}) for(int b: {0,10}){ printf("cut %d Hz res %d:",LP_HZ[a],b); double F=LP_HZ[a]; for(double m: {0.1,0.5,1.0,2.0,4.0}){ double f=F*m; if(f>20000){printf("  -");continue;} i32 st[FX_STATE]={0}; double si=0,co=0; int T=1500; for(int n=0;n<T;n++){ i32 d[64],w[64]; for(int i=0;i<64;i++) d[i]=(i32)(0x04000000*sin(2*M_PI*f*(n*64+i)/44100)); lowpass_run(st,d,w,a,b); if(n>=T/2)for(int i=0;i<64;i++){double p=2*M_PI*f*(n*64+i)/44100; si+=w[i]*sin(p); co+=w[i]*cos(p);} } double N=(T-T/2)*64; printf("  x%.1f %.1fdB",m,20*log10(2*sqrt(si*si+co*co)/N/0x04000000)); } printf("\n"); }
 // abuse: full-scale noise, knobs jumping every block, must stay bounded and settle to silence
 i32 st[FX_STATE]={0}; for(int n=0;n<200000;n++){ i32 d[64],w[64]; for(int i=0;i<64;i++) d[i]=(i32)((unsigned)rand()<<1^rand()); lowpass_run(st,d,w,rand()%LP_CUT,rand()%LP_RES);} i32 d[64]={0},w[64]; int n=0; for(;n<20000;n++){ lowpass_run(st,d,w,20,10); int z=1; for(int i=0;i<64;i++) if(abs(w[i])>64) z=0; if(z)break;} printf("after abuse: quiet in %d blocks\n",n);
 i32 s2[FX_STATE]={0}; for(int i=0;i<64;i++) d[i]=0x40000000; level_run(s2,d,w,32,0); printf("level 32/64 of 0.5: %d (expect %d)\n",w[63],0x20000000); }
