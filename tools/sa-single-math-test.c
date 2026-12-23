#include "core/cpu.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>

extern void o_ppc_fadds(CPUState*,u8,u8,u8),o_ppc_fsubs(CPUState*,u8,u8,u8),o_ppc_fmuls(CPUState*,u8,u8,u8);
extern bool o_ppc_fma(CPUState*,f64,f64,f64,bool,bool,bool,f64*),o_ppc_fctiw(CPUState*,f64,bool,u64*);
static u64 rs; static u64 rnd(void){rs^=rs<<13;rs^=rs>>7;rs^=rs<<17;return rs*0x2545F4914F6CDD1Dull;}
static f64 val(void){u64 r=rnd();union{u64 u;f64 d;u32 w[2];f32 f;}v;switch(r&15){
 case 0:v.u=rnd();return v.d; case 1:v.w[0]=(u32)rnd();return v.f; case 2:return 0.0; case 3:return -0.0;
 case 4:v.u=rnd()&0x800FFFFFFFFFFFFFull;return v.d; case 5:v.u=(rnd()&0x800FFFFFFFFFFFFFull)|0x7FF0000000000000ull;return (r&16)?v.d:(r&32?INFINITY:-INFINITY);
 case 6:v.u=(rnd()&0x800FFFFFFFFFFFFFull)|((u64)(895+(rnd()%6))<<52);return v.d; case 7:v.u=(rnd()&0x800FFFFFFFFFFFFFull)|((u64)(1147+(rnd()%6))<<52);return v.d;
 case 8:return (f64)(s64)(rnd()%4096)/2-1024; case 9:v.u=(rnd()&0x800FFFFFF0000000ull)|((u64)(1003+(rnd()%40))<<52)|((r&16)?0x10000000ull:0);return v.d;
 case 10:return ((f64)(s64)(rnd()%8)-4)*0.5+((r&16)?2147483645.0:-2147483646.0); case 11:v.u=(rnd()&0x800FFFFFFFFFFFFFull)|((u64)(1+(rnd()%60))<<52);return v.d;
 default:v.u=(rnd()&0x800FFFFFE0000000ull)|((u64)(1003+(rnd()%40))<<52);return v.d;}}
/* one state for each version */
static CPUState a,b;
static f64 edge(u64 r){union{u64 u;f64 d;}v;static const u64 at[6]={0x3810000000000000ull,0x3820000000000000ull,0x47EFFFFFE0000000ull,0x47F0000000000000ull,0x3690000000000000ull,0x36A0000000000000ull};v.u=at[r%6]+(((r>>8)&1)?(r>>40):0)-(((r>>9)&1)?(r>>36):0);v.u|=(r&0x400)?1ull<<63:0;return v.d;}
int main(int c,char**v){rs=strtoull(v[1],0,0)*0x9E3779B97F4A7C15ull|1;u64 n=strtoull(v[2],0,0),bad=0,cnt[5]={0};
 for(u64 i=0;i<n;++i){ if(i%64==0){u32 f=(u32)rnd();if(rnd()&1)f&=~0xF8u;a.fpscr=f;ppc_fpscr_control_updated(&a);}
  for(int k=0;k<4;++k){a.fpr[k]=val();a.ps1[k]=val();} if(i%4==0){u64 z=rnd();a.fpr[0]=edge(z);a.fpr[1]=(rnd()&1)?0.0:-0.0;a.fpr[2]=(rnd()&1)?1.0:-1.0;} a.fpscr=(a.fpscr&~0x7F000u)|((u32)rnd()&0x7F000u);
  memcpy(&b,&a,sizeof a);unsigned op=(unsigned)(rnd()%5);u32 q=(u32)rnd();u64 r1=1,r2=1;bool s1=0,s2=0;
  switch(op){case 0:ppc_fadds(&a,3,0,1);o_ppc_fadds(&b,3,0,1);break;case 1:ppc_fsubs(&a,3,0,1);o_ppc_fsubs(&b,3,0,1);break;
  case 2:ppc_fmuls(&a,3,0,2);o_ppc_fmuls(&b,3,0,2);break;
  case 3:s1=ppc_fma(&a,a.fpr[0],a.fpr[2],a.fpr[1],q&1,q&2,q&4,(f64*)&r1);s2=o_ppc_fma(&b,b.fpr[0],b.fpr[2],b.fpr[1],q&1,q&2,q&4,(f64*)&r2);break;
  case 4:s1=ppc_fctiw(&a,a.fpr[0],q&1,&r1);s2=o_ppc_fctiw(&b,b.fpr[0],q&1,&r2);break;}
  ++cnt[op]; if(memcmp(&a,&b,sizeof a)||r1!=r2||s1!=s2){if(bad++<5){u64 x[3];memcpy(x,b.fpr,24);printf("op %u q %x fpscr %08x/%08x in %016llx %016llx %016llx out %016llx %016llx\n",op,q&7,a.fpscr,b.fpscr,(unsigned long long)x[0],(unsigned long long)x[1],(unsigned long long)x[2],(unsigned long long)r1,(unsigned long long)r2);}memcpy(&a,&b,sizeof a);}}
 printf("seed %s: %llu cases, %llu differ\n",v[1],(unsigned long long)n,(unsigned long long)bad);return bad!=0;}
