// SPDX-License-Identifier: GPL-3.0-or-later
// The module's matrix path (standalone/module/affine.cpp) against the recompiled routine it stands in for:
// 100,000 random cases (in place, overlapping, signed zeros), the whole CPU state, the call chain and the memory
// around it compared; and the cases it must leave to the routine. The same for a matrix times a vector and a matrix's copy. tools/sa-affine-test.sh builds and runs it.
#undef NDEBUG
#include "../standalone/module/affine.cpp"
#include <array>
#include <cassert>
#include <cstdio>
#include <random>
#include <vector>
using B=uint8_t;using U=uint32_t;using Q=uint64_t;
namespace host { B* g_ram=nullptr; }
B* ptr(U x){return host::g_ram+(x-0x80000000u);}
void save32(B* p,U v){v=__builtin_bswap32(v);std::memcpy(p,&v,4);}

extern "C" void original(CPUState*,Q*,Q);
extern "C" void original_vector(CPUState*,Q*,Q);
// The game runs with flush to zero on (its non-IEEE mode): half the cases do
void flush_to_zero(bool on){
#if defined(__aarch64__)
 Q v;__asm__("mrs %0, fpcr":"=r"(v));v=on?v|1u<<24:v&~Q{1u<<24};__asm__("msr fpcr, %0"::"r"(v));
#else
 _mm_setcsr(on?0x9fc0:0x1f80);
#endif
}
constexpr Q route=0x80292c5cull<<32|SKIES_AFFINE_ENTRY;
constexpr U A=0x80011000, D=A+0x100, S=0x80012000;
CPUState fixture(){
 CPUState c{};
 c.gpr[1]=S+64;c.gpr[3]=A;c.gpr[4]=A+64;c.gpr[5]=D;
 c.hid2=0xe0000000u;c.pc=0x80292c4c;c.lr=route>>32;c.fpscr=0xa6184104;c.msr=0xa032;
 c.ram=host::g_ram;c.ram_size=24*1024*1024;c.downcount=-47;
 return c;
}
void reject(){
 auto bad=[](CPUState c,Q skip=4){
   Q chain[chain::WORDS]={};chain[BACK]=5;chain[PENDING]=skip;
   CPUState copy=c;
   assert(!SkiesTryAffine(&copy,chain,route));
   assert(!std::memcmp(&copy,&c,sizeof(c)));
 };
 auto c=fixture();
 bad(c,MOST_CYCLES+1);
 g_mem_write_journal=[](uint32_t,uint32_t,void*){};bad(c);g_mem_write_journal=nullptr;
 c.gpr[1]=A+64;bad(c);
 c=fixture();c.gpr[4]=0x817fffd4;bad(c);
 c=fixture();c.hid2=0;bad(c);
 c=fixture();c.hid2=0x80000000u;bad(c);
 c=fixture();c.ram=nullptr;bad(c);
 c=fixture();c.ram_size=0;bad(c);
 c=fixture();c.gqr[0]=1;bad(c);
 c=fixture();c.lr+=4;bad(c);
 c=fixture();c.fpscr|=2;bad(c);
 c=fixture();c.msr=0;bad(c);
 c=fixture();c.exception=1;bad(c);
 c=fixture();c.reserve_valid=true;bad(c);
 for(U x:{0x7f800000u,0x7fc00000u,1u,0x59000000u}){
   save32(ptr(A),x);bad(fixture());
 }
 save32(ptr(A),0);
}
// A matrix times a vector, the copy of a matrix: false at a difference, or when too few cases were taken
bool others(){
 std::mt19937 rng(9011);
 const auto fill=[&](U at,int words,int i){
   for(int j=0;j<words;++j){
     U u=rng();
     if(i<12)u=(i&1)?0x80000000u:0;
     else if(rng()%7==0)u&=0x80000000u;
     else if(i%3)u=(u&0x807fffff)|((112+rng()%30)<<23);
     else u=(u&0x807fffff)|((77+rng()%90)<<23);
     save32(ptr(at+4*j),u);
   }
 };
 for(const bool vector:{true,false}){
   const Q way=(route&~Q{0xffffffff})|(vector?SKIES_VECTOR_ENTRY:SKIES_MATRIX_COPY_ENTRY);
   unsigned applied=0;
   for(int i=0;i<100000;++i){
     CPUState c=fixture();
     c.gpr[4]=A+64;
     if(vector)c.gpr[5]=std::array<U,6>{A+64,D,A+48,A+68,A+60,A-12}[i%6];
     else c.gpr[4]=std::array<U,4>{D,A+48,A-48,A+64}[i%4];
     c.cr=rng();c.fpscr=(c.fpscr&~3u)|(rng()&0x1f000);
     const bool single=i%16;  // the halves an instruction passes on; the game's registers can hold more than a single
     for(int j=0;j<32;++j){c.fpr[j]=double(float(rng()));c.ps1[j]=single?double(float(int(rng()))):double(rng());}
     if(i%5==0)c.ps1[6]=0.0;
     if(i%5==1)c.ps1[12]=-0.0;
     fill(A-64,48,i);
     if(vector&&i%11==0)for(int k=0;k<3;++k){  // sums that cancel
       const auto x=rng()%1000,y=rng()%1000;const float f[4]={float(y),-float(x),1,0};
       for(int j=0;j<4;++j)save32(ptr(A+16*k+4*j),std::bit_cast<U>(f[j]));
       if(!k){save32(ptr(A+64),std::bit_cast<U>(float(x)));save32(ptr(A+68),std::bit_cast<U>(float(y)));save32(ptr(A+72),0);}
     }
     Q x[chain::WORDS]={};x[BACK]=i%100;x[PENDING]=1+i%200;x[CYCLES]=i%50;
     CPUState fast;std::memcpy(&fast,&c,sizeof(c));
     Q y[chain::WORDS];std::memcpy(y,x,sizeof(x));
     std::array<B,0x400> before,after;
     std::memcpy(before.data(),ptr(A-64),before.size());
     flush_to_zero(i%2);
     if(!SkiesTryAffine(&fast,y,way)){
       if(std::memcmp(&fast,&c,sizeof(c))||std::memcmp(x,y,sizeof(x))||std::memcmp(before.data(),ptr(A-64),before.size()))return false;
       continue;
     }
     ++applied;
     std::memcpy(after.data(),ptr(A-64),after.size());
     std::memcpy(ptr(A-64),before.data(),before.size());
     (vector?original_vector:original)(&c,x,way);
     if(std::memcmp(after.data(),ptr(A-64),after.size())||std::memcmp(&fast,&c,sizeof(c))||std::memcmp(x,y,sizeof(x))){
       std::printf("%s: case %d differs (memory %d, state %d, chain %d)\n",vector?"vector":"copy",i,
         !!std::memcmp(after.data(),ptr(A-64),after.size()),!!std::memcmp(&fast,&c,sizeof(c)),!!std::memcmp(x,y,sizeof(x)));
       for(int j=0;j<32;++j)if(std::memcmp(&fast.fpr[j],&c.fpr[j],8)||std::memcmp(&fast.ps1[j],&c.ps1[j],8))
         std::printf(" f%d %a %a / %a %a\n",j,fast.fpr[j],fast.ps1[j],c.fpr[j],c.ps1[j]);
       std::printf(" fpscr %08x %08x pc %08x %08x down %lld %lld\n",unsigned(fast.fpscr),unsigned(c.fpscr),unsigned(fast.pc),unsigned(c.pc),(long long)fast.downcount,(long long)c.downcount);
       return false;
     }
   }
   std::printf("%s: applied %u of 100000, all the same\n",vector?"vector":"copy",applied);
   if(applied<60000)return false;
 }
 // Left to the routine: an output over the matrix, a number out of range, a half that isn't a single, the switch's modes
 const auto left=[](CPUState c,U entry){
   Q chain[chain::WORDS]={};CPUState same;std::memcpy(&same,&c,sizeof(c));
   return !SkiesTryAffine(&c,chain,(route&~Q{0xffffffff})|entry)&&!std::memcmp(&same,&c,sizeof(c));
 };
 auto c=fixture();c.gpr[5]=A+44;if(!left(c,SKIES_VECTOR_ENTRY))return false;
 c=fixture();c.gpr[4]=A+32;if(!left(c,SKIES_MATRIX_COPY_ENTRY))return false;
 c=fixture();c.ps1[6]=0.1;if(!left(c,SKIES_VECTOR_ENTRY))return false;
 c=fixture();c.gqr[0]=1;if(!left(c,SKIES_VECTOR_ENTRY)||!left(c,SKIES_MATRIX_COPY_ENTRY))return false;
 for(U x:{0x7f800000u,0x7fc00000u,1u}){
   save32(ptr(A+16),x);
   if(!left(fixture(),SKIES_VECTOR_ENTRY)||!left(fixture(),SKIES_MATRIX_COPY_ENTRY))return false;
 }
 save32(ptr(A+16),0);
 return true;
}
int CopyTest();  // sa-copy-test.cpp
int main(){
 if(CopyTest())return 1;
 std::vector<B> mem(24*1024*1024);
 host::g_ram=mem.data();
 save32(ptr(SKIES_AFFINE_CONSTANT+4),0x3f800000);
 setenv("SKIES_AFFINE","1",1);
 assert(enabled());reject();
 unsigned applied=0,verified=0,errors=0;
 std::mt19937 rng(4573);
 for(unsigned i=0;i<100000;++i){
   CPUState c=fixture();
   c.gpr[5]=std::array<U,6>{A,A+64,A+8,A+60,D,D+12}[i%6];
   c.cr=rng();
   for(int j=0;j<32;++j){c.fpr[j]=double(rng());c.ps1[j]=double(rng());}
   for(int j=0;j<32;++j){
     U u=rng();
     if(i<12)u=(i&1)?0x80000000u:0;
     else if(i%3)u=(u&0x807fffff)|((105+rng()%45)<<23);
     else u=(u&0x807fffff)|((87+rng()%80)<<23);
     save32(ptr(A+4*j),u);
   }
   Q x[chain::WORDS]={};x[BACK]=i%100;x[PENDING]=1+i%(MOST_CYCLES-2);
   CPUState fast;std::memcpy(&fast,&c,sizeof(c));
   Q y[chain::WORDS];std::memcpy(y,x,sizeof(x));
   std::array<B,0x1100> before,after;
   std::memcpy(before.data(),ptr(A),before.size());
   flush_to_zero(i%2);
   if(!SkiesTryAffine(&fast,y,route))continue;
   ++applied;
   std::memcpy(after.data(),ptr(A),after.size());
   std::memcpy(ptr(A),before.data(),before.size());
   original(&c,x,route);
   if(std::memcmp(after.data(),ptr(A),after.size()) || std::memcmp(&fast,&c,sizeof(c)) || std::memcmp(x,y,sizeof(x)))++errors;
   else ++verified;
   if(errors){std::fprintf(stderr,"case %u\n",i);break;}
 }
 flush_to_zero(false);
 std::printf("applied %u matches %u errors %u\n",applied,verified,errors);
 const bool rest=others();
 flush_to_zero(false);
 return !errors && verified>=99990 && rest ?0:1;
}
