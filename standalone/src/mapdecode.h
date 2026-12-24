// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <string_view>

namespace mapdecode {
using U=std::uint32_t;
using Byte=std::uint8_t;
// Limited to the observed US rev 0 return reads, by file name: a file's place on the disc isn't the same in the disc's
// own table and in the one a Dolphin build's state holds.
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
struct Step {
  Byte *job,*window,*dest;
  U inCount,outCount,pos,head,flags,stage,token,start,base;
  U r0,r4,r5,r6,r7,r9,pc,ctr,cr,xer,cycles=0;
  Byte data[48]; U groups=0,r10,r11,r12,r28,r29,r30,r31;
  template<class State> bool run(const State& c,Byte* ram){
    if(!current)return false;
    const U limit=current->packed,bound=current->expanded;
    const U obj=c.gpr[3];
    if(!valid(obj,132) || c.pc<0x801c6f34u || c.pc>0x801c7450u || (obj&3) || c.lr!=0x801c6b74 || c.downcount || (c.xer&0x80000000))return false;
    job=ram+(obj-0x80000000);
    const U src=get(job+112),out=get(job+72),ring=get(job+120);
    if(!input || src!=input || get(job+96)!=limit || job[92]!=9 || c.gpr[8]!=out ||
       !valid(src,131072) || !valid(out,bound) || !valid(ring,4096))return false;
    if(overlap(obj,132,src,131072)||overlap(obj,132,out,bound)||overlap(obj,132,ring,4096)||
       overlap(src,131072,out,bound)||overlap(src,131072,ring,4096)||overlap(out,bound,ring,4096))return false;
    auto srcBytes=ram+(src-0x80000000);
    inCount=get(job+100);outCount=get(job+104);pos=get(job+108);head=get(job+116);
    if(inCount<16 || inCount>limit-33 || outCount>bound-80 || pos>131039 || head>=4096 || inCount!=16+loaded+pos)return false;
    base=outCount;start=head;
    dest=ram+(out-0x80000000)+base;
    window=ram+(ring-0x80000000);
    flags=get(job+128);stage=job[93];token=get(job+124);
    r0=c.gpr[0];r4=c.gpr[4];r5=c.gpr[5];r6=c.gpr[6];r7=c.gpr[7];r9=c.gpr[9];
    r10=c.gpr[10];r11=c.gpr[11];r12=c.gpr[12];r28=c.gpr[28];r29=c.gpr[29];r30=c.gpr[30];r31=c.gpr[31];
    pc=c.pc&0xffff;ctr=c.ctr;cr=c.cr>>28;xer=c.xer;
    auto emit=[&](Byte b){data[outCount++-base]=b;r7=head;head=(head+1)&4095;r9=ring;};
    while(cycles<256){
      if(outCount-base>39 || pos>=131071 || inCount>=limit-2)return false;
      switch(pc){
      case 0x6f34:
        if(stage==2){cycles+=3;r4=2;cr=2;pc=0x7048;break;}
        if(stage==3){cycles+=8;r4=3;cr=8;pc=0x7100;break;}
        if(stage!=1)return false;
        cycles+=12;flags>>=1;r5=flags;
        if(flags&256){r4=256;cr=4;pc=0x7024;break;}
        r5=pos;r0=srcBytes[pos++];++inCount;r6=src;r7=1;
        flags=0xff00|r0;cycles+=24;cr=(flags&1)?4:2;
        if(flags&1){r4=stage=2;cycles+=3;pc=0x7008;}
        else {r4=0;pc=0x7000;}
        break;
      case 0x7000:
        r4=stage=3;cycles+=2;
        [[fallthrough]];
      case 0x7008:
        r4=131072;r5=pos;cr=8;cycles+=4;pc=0x6f34;break;
      case 0x7024:
        r4=stage=(flags&1)?2:3;cr=(flags&1)?4:2;cycles+=6;pc=0x6f34;break;
      case 0x7048:
        if(stage!=2)return false;
        r0=srcBytes[pos++];++inCount;emit(r0);r6=head;stage=1;r4=131072;r5=pos;
        cr=8;cycles+=36;pc=0x6f34;break;
      case 0x7100:
        if(stage!=3)return false;
        token=(token&0xffffff)|(U(srcBytes[pos++])<<24);++inCount;stage=4;cycles+=25;
        token=(token&0xff00ffff)|(U(srcBytes[pos++])<<16);++inCount;
        r4=inCount;r5=0;r6=token>>24;r7=1;r9=(token>>16)&255;cr=4;
        cycles+=22;pc=0x7200;break;
      case 0x7200:
        if(stage!=4 || r5!=0 || r6>255 || r9>255)return false;
        r7=(r9&15)+2;r6|=(r9&240)<<4;xer&=~0x20000000u;
        r9=r7-8;r4=r7+1;cr=(r4==8)?2:8;cycles+=8;pc=0x743c;
        if(r7>=8){r4=r7>>3;ctr=r4;cr=r9?4:2;cycles+=5;pc=0x7234;}
        break;
      case 0x7234:{
        if(stage!=4 || !ctr || ctr>2 || r5>8 || r7>17 || r5+8>r7 || r6>4095)return false;
        // The original unrolled block updates the ring after each byte.
        for(unsigned k=0;k<8;++k){
          const U idx=(r6+r5++)&4095,local=(idx-start)&4095;
          const Byte val=local<outCount-base?data[local]:window[idx];
          data[outCount++-base]=val;
          r9=head;head=(head+1)&4095;
          if(k==5)r28=val;
          if(k==6)r11=val;
          if(k==7)r0=val;
        }
        r4=head; r10=r12=r29=r30=r31=ring;
        if(cycles==0 || cycles+131>=256)return false;
        ++groups;cycles+=131;
        if(!--ctr)pc=0x743c;
        break;
      }
      case 0x743c:
        if(stage!=4 || r7>17 || r5>r7 || r7-r5>7)return false;
        ctr=r7+1-r5;r4=ctr;cr=r5==r7?2:8;cycles+=6;pc=0x7450;break;
      case 0x7450:{
        if(stage!=4 || !ctr || ctr>8)return false;
        U idx=(r6+r5++)&4095;
        U local=(idx-start)&4095;
        r0=local<outCount-base?data[local]:window[idx];
        emit(r0);r4=head;cycles+=18;
        if(!--ctr){r5=pos;r4=131072;stage=1;cr=8;cycles+=6;pc=0x6f34;}
        break;
      }
      default:return false;
      }
    }
    if(pc==0x7234)return false;
    pc+=0x801c0000u;
    return true;
  }
  template<class State> void regs(State& c)const{
    c.gpr[0]=r0;c.gpr[4]=r4;c.gpr[5]=r5;c.gpr[6]=r6;c.gpr[7]=r7;c.gpr[9]=r9;
    c.gpr[10]=r10;c.gpr[11]=r11;c.gpr[12]=r12;c.gpr[28]=r28;c.gpr[29]=r29;c.gpr[30]=r30;c.gpr[31]=r31;
    c.pc=pc;c.ctr=ctr;c.cr=(c.cr&0x0fffffff)|(cr<<28);c.xer=xer;c.downcount=-int(cycles);
  }
  void commit()const{
    for(U i=0;i<outCount-base;i++)dest[i]=window[(start+i)&4095]=data[i];
    put(job+100,inCount);put(job+104,outCount);put(job+108,pos);put(job+116,head);
    put(job+124,token);put(job+128,flags);job[93]=stage;
  }
  bool matches() const {
    for(U i=0;i<outCount-base;i++)if(dest[i]!=data[i]||window[(start+i)&4095]!=data[i])return false;
    return inCount==get(job+100)&&outCount==get(job+104)&&pos==get(job+108)&&head==get(job+116)&&
      token==get(job+124)&&flags==get(job+128)&&stage==job[93];
  }
};
}
