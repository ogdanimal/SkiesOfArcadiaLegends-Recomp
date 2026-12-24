// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <string_view>

#include "tuning_disc.h"

namespace mapdecode {
using U=std::uint32_t;
using Byte=std::uint8_t;
// Limited to the reads seen on the return and at a battle's start, by file name: a file's place on the disc isn't the
// same in the disc's own table and in the one a Dolphin build's state holds. Japan's sizes: setup().
struct Asset {
 const char *name; bool model; U packed,expanded;
 unsigned refills=0,attempts=0,accepted=0,verified=0,errors=0,bytes=0,bulk=0;
};
inline Asset assets[]={
 {"a099e.mld",false,613040,1019904},
 {"a099aa.mld",false,341024,570720},
 {"mg000.mld",true,312906,608064}
};
inline Asset* current=nullptr;
inline U input=0,loaded=0;
inline int mode=0;
inline void setup(const host::TuningDisc& disc){
  assets[1].packed=disc.map_packed;assets[1].expanded=disc.map_unpacked;
  assets[2].packed=disc.model_packed;assets[2].expanded=disc.model_unpacked;
}
inline void reset(){current=nullptr;input=0;loaded=0;}
inline void request(bool returning, bool model, std::string_view file, std::uint64_t at, U len, U dest){
  reset();
  if(!mode||(!returning && !model)||dest>0x017e0000u)return;
  for(auto& a:assets){
    if ((a.model ? !model : !returning) || file!=a.name) continue;
    if(at<16||at>=a.packed)continue;
    U rel=U(at-16);
    if(rel%131072 || len!=std::min(131072u,(a.packed-16-rel+31u)&~31u))return;
    current=&a; ++a.refills;
    input=dest|0x80000000u;
    loaded=rel;
    return;
  }
}
inline U get(const Byte* p){return (U(p[0])<<24)|(U(p[1])<<16)|(U(p[2])<<8)|p[3];}
inline void put(Byte* p,U x){p[0]=x>>24;p[1]=x>>16;p[2]=x>>8;p[3]=x;}
inline bool valid(U a,U size){return a>=0x80003000 && a<=0x81800000-size;}
inline bool overlap(U a,U n,U b,U m){return a<b+m && b<a+n;}

// A speculative dispatch. No guest writes until the complete result is known.
// The recompiled code is one function per 512 bytes of address, and a dispatch can end, once it has run 256 cycles, only
// where it goes from one to the next or at the head of a loop within one. The game's code is the same on the three discs
// but SHIFT bytes on, so those places differ. Here everything goes by the USA addresses; Chunk() knows the edges.
template<U SHIFT> struct Step {
  Byte *job,*window,*dest;
  U inCount,outCount,pos,head,flags,stage,token,start,base;
  U r0,r4,r5,r6,r7,r9,pc,ctr,cr,xer,cycles=0;
  // The last byte is out but not in the window yet: a dispatch ended between the two
  bool pending=false;
  Byte data[48]; U groups=0,r10,r11,r12,r28,r29,r30,r31;
  static constexpr U Chunk(U at){return (0x801c0000u+at+SHIFT)>>9;}
  // Does a dispatch look at its cycles on the way from FROM to TO?
  static constexpr bool Checks(U from,U to){
    if(Chunk(from)!=Chunk(to))return true;
    if(to==0x6f34)return true;
    if(to==0x7234)return Chunk(0x7438)==Chunk(0x7234);
    if(to==0x7450)return Chunk(0x7494)==Chunk(0x7450);
    return false;
  }
  template<U FROM,U TO> bool go(){pc=TO;return Checks(FROM,TO);}
  template<class State> bool run(const State& c,Byte* ram){
    if(!current)return false;
    const U limit=current->packed,bound=current->expanded;
    const U obj=c.gpr[3];
    if(!valid(obj,132) || c.pc<0x801c6f34u+SHIFT || c.pc>0x801c7480u+SHIFT || (obj&3) || c.lr!=0x801c6b74u+SHIFT || c.downcount || (c.xer&0x80000000))return false;
    job=ram+(obj-0x80000000);
    const U src=get(job+112),out=get(job+72),ring=get(job+120);
    if(!input || src!=input || get(job+96)!=limit || job[92]!=9 || c.gpr[8]!=out ||
       !valid(src,131072) || !valid(out,bound) || !valid(ring,4096))return false;
    if(overlap(obj,132,src,131072)||overlap(obj,132,out,bound)||overlap(obj,132,ring,4096)||
       overlap(src,131072,out,bound)||overlap(src,131072,ring,4096)||overlap(out,bound,ring,4096))return false;
    auto srcBytes=ram+(src-0x80000000);
    pc=(c.pc-SHIFT)&0xffff;
    inCount=get(job+100);outCount=get(job+104);pos=get(job+108);head=get(job+116);
    // In the middle of a byte the place in the buffer is already counted, or the byte already out
    if(inCount<16 || inCount>limit-33 || outCount>bound-80 || pos>131039 || head>=4096 ||
       inCount+(pc==0x7080)!=16+loaded+pos)return false;
    r0=c.gpr[0];r4=c.gpr[4];r5=c.gpr[5];r6=c.gpr[6];r7=c.gpr[7];r9=c.gpr[9];
    r10=c.gpr[10];r11=c.gpr[11];r12=c.gpr[12];r28=c.gpr[28];r29=c.gpr[29];r30=c.gpr[30];r31=c.gpr[31];
    dest=ram+(out-0x80000000);
    window=ram+(ring-0x80000000);
    base=outCount;start=head;
    if(pc==0x7280||pc==0x7480){
      if(!base || r0!=dest[base-1])return false;
      data[0]=r0;--base;
    }
    dest+=base;
    flags=get(job+128);stage=job[93];token=get(job+124);
    ctr=c.ctr;cr=c.cr>>28;xer=c.xer;
    auto emit=[&](Byte b){data[outCount++-base]=b;r7=head;head=(head+1)&4095;r9=ring;};
    const auto byteAt=[&](U i){const U idx=i&4095,local=(idx-start)&4095;return Byte(local<outCount-base?data[local]:window[idx]);};
    for(bool check=true;;){
      if(check && cycles>=256)break;
      if(outCount-base>39 || pos>=131071 || inCount>=limit-2)return false;
      switch(pc){
      case 0x6f34:
        if(stage==2){cycles+=3;r4=2;cr=2;check=go<0x6f3c,0x7048>();break;}
        if(stage==3){cycles+=8;r4=3;cr=8;check=go<0x6f60,0x7100>();break;}
        if(stage!=1)return false;
        cycles+=12;flags>>=1;r5=flags;
        if(flags&256){r4=256;cr=4;check=go<0x6f74,0x7024>();break;}
        r5=pos;r0=srcBytes[pos++];++inCount;r6=src;r7=1;
        flags=0xff00|r0;cycles+=24;cr=(flags&1)?4:2;
        if(flags&1){r4=stage=2;cycles+=3;check=go<0x6ffc,0x7008>();}
        else {r4=0;check=go<0x6ff0,0x7000>();}
        break;
      case 0x7000:
        r4=stage=3;cycles+=2;
        check=go<0x7004,0x7008>();break;
      case 0x7008:
        r4=131072;r5=pos;cr=8;cycles+=4;check=go<0x7014,0x6f34>();break;
      case 0x7024:
        r4=stage=(flags&1)?2:3;cr=(flags&1)?4:2;cycles+=6;check=go<0x7038,0x6f34>();
        static_assert(Chunk(0x7024)==Chunk(0x7044));
        break;
      case 0x7048:
        if(stage!=2)return false;
        r5=pos++;r0=pos;r4=limit;r6=src;r7=1;cr=8;cycles+=12;check=go<0x707c,0x7080>();break;
      case 0x7080:
        if(stage!=2 || r5+1!=pos)return false;
        r0=srcBytes[r5];++inCount;emit(r0);r6=head;stage=1;r4=131072;r5=pos;
        cr=8;cycles+=24;check=go<0x70f0,0x6f34>();break;
      case 0x7100:
        if(stage!=3)return false;
        r5=inCount;r4=limit;cr=8;cycles+=4;check=go<0x710c,0x7118>();break;
      case 0x7118:
        if(stage!=3)return false;
        static_assert(Chunk(0x7118)==Chunk(0x71fc));
        token=(token&0xffffff)|(U(srcBytes[pos++])<<24);++inCount;stage=4;cycles+=21;
        token=(token&0xff00ffff)|(U(srcBytes[pos++])<<16);++inCount;
        r4=inCount;r5=0;r6=token>>24;r7=1;r9=(token>>16)&255;cr=4;
        cycles+=22;check=go<0x71fc,0x7200>();break;
      case 0x7200:
        if(stage!=4 || r5!=0 || r6>255 || r9>255)return false;
        r7=(r9&15)+2;r6|=(r9&240)<<4;xer&=~0x20000000u;
        r9=r7-8;r4=r7+1;cr=(r4==8)?2:8;cycles+=8;
        if(r7>=8){r4=r7>>3;ctr=r4;cr=r9?4:2;cycles+=6;check=go<0x7230,0x7234>();}
        else check=go<0x721c,0x743c>();
        break;
      // Eight bytes, the window written after each. An edge falls after the first one's
      // way out (Europe, 0x7280), three (Japan, 0x7310) or seven (USA, 0x7400)
      case 0x7234:
        if(stage!=4 || !ctr || ctr>2 || r5>8 || r7>17 || r5+8>r7 || r6>4095)return false;
        r4=r6+r5;r0=byteAt(r4);
        r10=r4+4;r9=r4+5;r30=(r4+1)&4095;r31=(r4+2)&4095;r12=(r4+3)&4095;r11=r10&4095;r29=head;r28=ring;
        data[outCount++-base]=r0;
        cycles+=19;check=go<0x727c,0x7280>();break;
      case 0x7280:{
        if(stage!=4 || !ctr || ctr>2 || r5>8 || r7>17 || r5+8>r7 || r4!=r6+r5 || r29!=head || r28!=ring)return false;
        head=(head+1)&4095;r10=(r4+5)&4095;
        for(unsigned k=1;k<3;++k){r28=byteAt(r4+k);data[outCount++-base]=r28;r9=head;head=(head+1)&4095;}
        r0=head;r29=r30=r31=ring;
        cycles+=36;check=go<0x730c,0x7310>();break;
      }
      case 0x7310:{
        if(stage!=4 || !ctr || ctr>2 || r5>8 || r7>17 || r5+8>r7 || r4!=r6+r5 || r31!=ring)return false;
        for(unsigned k=3;k<7;++k){
          const Byte val=byteAt(r4+k);
          data[outCount++-base]=val;
          r9=head;head=(head+1)&4095;
          if(k==5)r28=val;
          if(k==6)r11=val;
        }
        r0=(r4+7)&4095;r5+=8;r4=head;r10=r12=ring;
        cycles+=60;check=go<0x73fc,0x7400>();break;
      }
      case 0x7400:
        if(stage!=4 || !ctr || ctr>2 || r5<8 || r5>r7 || r7>17 || r0>4095 || r4!=head)return false;
        r0=byteAt(r0);data[outCount++-base]=r0;
        r9=head;r4=head=(head+1)&4095;r10=ring;
        ++groups;cycles+=15;
        if(--ctr)check=go<0x7438,0x7234>();
        else check=go<0x7438,0x743c>();
        break;
      case 0x743c:
        if(stage!=4 || r7>17 || r5>r7 || r7-r5>7)return false;
        ctr=r7+1-r5;r4=ctr;cr=r5==r7?2:8;cycles+=6;check=go<0x744c,0x7450>();break;
      case 0x7450:
        if(stage!=4 || !ctr || ctr>8)return false;
        r0=byteAt(r6+r5++);data[outCount++-base]=r0;
        r7=head;r9=ring;r4=head+1;cycles+=12;check=go<0x747c,0x7480>();break;
      case 0x7480:
        if(stage!=4 || !ctr || ctr>8 || r7!=head)return false;
        head=(head+1)&4095;r4=head;cycles+=6;
        if(--ctr)check=go<0x7494,0x7450>();
        else {r5=pos;r4=131072;stage=1;cr=8;cycles+=6;static_assert(Chunk(0x7498)==Chunk(0x74ac));check=go<0x74ac,0x6f34>();}
        break;
      default:return false;
      }
    }
    pending=pc==0x7280||pc==0x7480;
    pc+=0x801c0000u+SHIFT;
    return true;
  }
  template<class State> void regs(State& c)const{
    c.gpr[0]=r0;c.gpr[4]=r4;c.gpr[5]=r5;c.gpr[6]=r6;c.gpr[7]=r7;c.gpr[9]=r9;
    c.gpr[10]=r10;c.gpr[11]=r11;c.gpr[12]=r12;c.gpr[28]=r28;c.gpr[29]=r29;c.gpr[30]=r30;c.gpr[31]=r31;
    c.pc=pc;c.ctr=ctr;c.cr=(c.cr&0x0fffffff)|(cr<<28);c.xer=xer;c.downcount=-int(cycles);
  }
  void commit()const{
    for(U i=0;i<outCount-base;i++){dest[i]=data[i];if(!pending || i+1<outCount-base)window[(start+i)&4095]=data[i];}
    put(job+100,inCount);put(job+104,outCount);put(job+108,pos);put(job+116,head);
    put(job+124,token);put(job+128,flags);job[93]=stage;
  }
  bool matches() const {
    for(U i=0;i<outCount-base;i++)if(dest[i]!=data[i]||((!pending || i+1<outCount-base) && window[(start+i)&4095]!=data[i]))return false;
    return inCount==get(job+100)&&outCount==get(job+104)&&pos==get(job+108)&&head==get(job+116)&&
      token==get(job+124)&&flags==get(job+128)&&stage==job[93];
  }
};
}
