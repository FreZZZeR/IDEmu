#include "common.h"
#define QCAP (2*1024*1024)
volatile int br_lock_v;
static u32 Q[QCAP];
static volatile u32 *R, *shared_owner;
static u32 *P, *shared_q, *shared_p;
static u32 qn, reply_len, reply_cap; static int inited,dummy;
static u32 dummyrep[4];
extern int getpid(void), kill(int,int), *__get_errno_ptr(void);
void br_init(void){
  if(__atomic_load_n(&inited,__ATOMIC_ACQUIRE)==2) return;
  int expected=0;
  if(!__atomic_compare_exchange_n(&inited,&expected,1,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED)){
    while(__atomic_load_n(&inited,__ATOMIC_ACQUIRE)!=2) sched_yield();
    return;
  }
  R=(volatile u32*)mmap_device_memory(0,0x1000,0xb00,0,0x7ff00000ULL);
  u32 *b=(u32*)mmap_device_memory(0,0x1000000,0x300,0,0x7e000000ULL);
  P=dummyrep;
  if((int)R==-1||(int)b==-1) dummy=1;
  else { shared_q=b; shared_p=b+QCAP; shared_owner=b+QCAP-1; } /* br_begin reserves the final eight words. */
  __atomic_store_n(&inited,2,__ATOMIC_RELEASE);
}
u32 *br_begin(u32 op,u32 n){
  if(n>QCAP-10) return NULL;
  if(qn>QCAP-10-n) br_flush();
  u32 *p=Q+qn; p[0]=op; p[1]=n; qn+=2+n; return p+2;
}
static void transfer(int reply){
  if(!qn) return;
  if(dummy){ qn=0; reply_len=0; dummyrep[0]=0; return; }
  /* HMI and native Screen clients share the MMIO buffer, not their batches. */
  u32 pid=(u32)getpid(), owner, expected;
  for(;;){
    expected=0;
    if(__atomic_compare_exchange_n(shared_owner,&expected,pid,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED)) break;
    owner=expected;
    if(kill((int)owner,0)<0 && *__get_errno_ptr()==3){ /* ESRCH: a stopped client cannot strand the bridge. */
      __atomic_compare_exchange_n(shared_owner,&owner,0,0,__ATOMIC_ACQ_REL,__ATOMIC_RELAXED);
    }
    usleep(50);
  }
  u32 n=qn*4; qn=0;
  memcpy(shared_q,Q,n);
  __atomic_thread_fence(__ATOMIC_SEQ_CST);
  R[0]=n;
  __atomic_thread_fence(__ATOMIC_SEQ_CST);
  if(reply){
    reply_len=R[2];
    if(reply_len>QCAP*4) reply_len=0;
    if(reply_len>reply_cap){
      u32 *p=(u32*)malloc(reply_len);
      if(p){ if(P!=dummyrep) free(P); P=p; reply_cap=reply_len; }
      else reply_len=0;
    }
    if(reply_len) memcpy(P,shared_p,reply_len);
  }
  __atomic_store_n(shared_owner,0,__ATOMIC_RELEASE);
}
void br_flush(void){ transfer(0); }
u32 br_sync(u32 **rep){
  transfer(1); *rep=P;
  return dummy?0:reply_len;
}
static void putstr(const char*s,u32 a,u32 b,u32 c){
  u32 l=strlen(s); u32 nw=(l+3)/4;
  u32 *p=br_begin(OP_LOG,4+nw); p[0]=l; p[1]=a; p[2]=b; p[3]=c; memcpy(p+4,s,l);
}
void br_logx(const char*s,u32 a,u32 b,u32 c){ LOCK(); putstr(s,a,b,c); br_flush(); UNLOCK(); }
void br_log(const char*s){ br_logx(s,0,0,0); }
