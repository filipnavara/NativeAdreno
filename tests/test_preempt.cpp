// SPDX-License-Identifier: MIT
#include "NativeAdrenoPreempt.h"
#include <cassert>
#include <cstdio>
#include <vector>
struct Peer {uint32_t cntl=0;uint64_t now=0;bool fail=false;std::vector<uint32_t> order;};
static int write(void *v,uint32_t r,uint32_t n) {auto &p=*(Peer*)v;p.order.push_back(r);if(p.fail)return 1;if(r==0x08a0)p.cntl=n;return 0;}
static int read(void *v,uint32_t r,uint32_t *n) {*n=r==0x08a0?((Peer*)v)->cntl:0;return 0;}
static int barrier(void *) {return 0;}
static int gmu(void *v,uint32_t,uint32_t n) {((Peer*)v)->order.push_back(n?0xaabb:0xccdd);return 0;}
static uint64_t now(void *v) {return ((Peer*)v)->now;}
int main() {
 Peer p;NativeAdrenoPreempt a;NativeAdrenoPreemptIo io{&p,write,read,barrier,&p,gmu,nullptr,0};
 uint8_t r0[64]{},r1[64]{},s0[32]{},s1[32]{};
 NativeAdrenoPreemptRings rings{{0x10000,0x20000},{0x30000,0x40000},{r0,r1},{s0,s1}};
 assert(!a.attach(&io,rings,0,now,&p));p.order.clear();
 assert(a.trigger(1,true) && p.order.front()==0xaabb && p.cntl==0x341);
 assert(!a.complete() && a.stats().faulted==0);p.now=40000;assert(!a.timedOut(1000000));
 p.cntl=0x340;assert(a.complete() && a.loaded()==1 && p.order.back()!=0xccdd);
 assert(a.releaseKeepalive() && p.order.back()==0xccdd);
 assert(a.trigger(0,true));p.now+=1000001;assert(a.timedOut(1000000));a.noteTimeout(nullptr);assert(a.stats().faulted==1);
 a.restart(1);assert(p.order.back()==0xccdd && !a.inFlight());
 p.fail=true;assert(!a.trigger(0,true) && p.order.back()==0xccdd && a.stats().faulted==2);
 assert(!a.detach());std::puts("PASS preemption GMEM, keepalive ordering, pending poll, timeout, restart and refused trigger");
 /* Gen8 (a8xx_preempt.c): the context-switch block at 0x08c0 (SMMU_INFO 0x08c1, RESTORE_ADDR 0x08c3) and the keepalive at 0x1f7e5. */
 {
  struct Gen8 {uint32_t cntl=0;std::vector<uint32_t> regs,gmu;} g;
  auto w=[](void *v,uint32_t r,uint32_t n)->int {auto &q=*(Gen8*)v;q.regs.push_back(r);if(r==0x08c0)q.cntl=n;return 0;};
  auto rd=[](void *v,uint32_t r,uint32_t *n)->int {*n=r==0x08c0?((Gen8*)v)->cntl:0;return 0;};
  auto gm=[](void *v,uint32_t r,uint32_t n)->int {((Gen8*)v)->gmu.push_back(r<<1|n);return 0;};
  NativeAdrenoPreempt b;NativeAdrenoPreemptIo io8{&g,w,rd,barrier,&g,gm,NativeAdrenoRegisterTable::gen8(),1};
  assert(!b.attach(&io8,rings,0,now,&p));
  assert(g.regs.size()==3 && g.regs[0]==0x8e50 && g.regs[1]==0x08c1 && g.regs[2]==0x08c2);g.regs.clear();
  assert(b.trigger(1,false) && g.gmu.front()==(0x1f7e5u<<1|1) && g.cntl==0x201);
  assert(g.regs.size()==5 && g.regs[0]==0x08c1 && g.regs[1]==0x08c2 && g.regs[2]==0x08c3 && g.regs[3]==0x08c4 && g.regs[4]==0x08c0);
  g.cntl=0x200;assert(b.complete() && b.loaded()==1 && b.releaseKeepalive() && g.gmu.back()==(0x1f7e5u<<1));
  std::puts("PASS gen8 preemption registers and keepalive");
 }
}
