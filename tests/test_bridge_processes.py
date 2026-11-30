"""Independent guest processes must not overwrite each other's GL batches/replies."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

HARNESS = r'''
#include <assert.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <signal.h>
static unsigned *shared, *registers;
static void submit(unsigned bytes);
void *mmap_device_memory(void *p,unsigned long size,int prot,int flags,unsigned long long addr){
  return addr==0x7ff00000ULL ? registers : shared;
}
int *__get_errno_ptr(void){return &errno;}
int bridge_kill(int pid,int sig){
  if(!sig && registers[17] && pid==(int)registers[18]){errno=EPERM;return -1;}
  return kill(pid,sig);
}
#define kill bridge_kill
#include "bridge-under-test.c"
#undef kill
static void submit(unsigned bytes){
  assert(bytes==6*sizeof(unsigned));
  if(shared[2]==5000){kill(getpid(),9);_exit(99);}
  assert(__sync_add_and_fetch(registers+16,1)==1);
  unsigned value=shared[2];
  usleep(100);
  assert(shared[0]==123 && shared[1]==4);
  assert(shared[3]==(value^0x12345678) && shared[4]==value+7 && shared[5]==value+9);
  shared[0x200000]=value;
  registers[2]=value==6000?QCAP*4+1:4;
  assert(__sync_sub_and_fetch(registers+16,1)==0);
}
static void reset_client(void){inited=0;qn=0;br_lock_v=0;}
static void run_client(unsigned identity){
  for(unsigned i=0;i<100;i++){
    unsigned *reply,*p; unsigned value=identity+i;
    LOCK();p=br_begin(123,4);p[0]=value;p[1]=value^0x12345678;p[2]=value+7;p[3]=value+9;
    assert(br_sync(&reply)==4);
    usleep(50);
    assert(reply[0]==value);
    UNLOCK();
  }
}
int main(void){
  shared=mmap(0,0x1000000,PROT_READ|PROT_WRITE,MAP_SHARED|MAP_ANON,-1,0);
  registers=mmap(0,0x1000,PROT_READ|PROT_WRITE,MAP_SHARED|MAP_ANON,-1,0);
  assert(shared!=MAP_FAILED && registers!=MAP_FAILED);
  br_init();
  assert(br_begin(123,0xffffffffu)==NULL && qn==0);
  assert(br_begin(123,QCAP-9)==NULL && qn==0);
  assert(br_begin(123,QCAP-10)==Q+2 && qn==QCAP-8);
  qn=0;
  unsigned *pending=br_begin(123,4);
  pending[0]=100;pending[1]=100^0x12345678;pending[2]=107;pending[3]=109;
  pid_t child=fork();assert(child>=0);
  if(!child){reset_client();run_client(1000);_exit(0);}
  int status;waitpid(child,&status,0);assert(WIFEXITED(status)&&WEXITSTATUS(status)==0);
  /* A child completing even one valid request must not alter this unflushed batch. */
  assert(pending[0]==100 && pending[1]==(100^0x12345678));
  unsigned *reply;assert(br_sync(&reply)==4 && reply[0]==100);
  child=fork();assert(child>=0);
  if(!child){reset_client();run_client(2000);_exit(0);}
  run_client(3000);
  waitpid(child,&status,0);assert(WIFEXITED(status)&&WEXITSTATUS(status)==0);
  /* A terminated native client must not strand the next HMI transaction. */
  child=fork();assert(child>=0);
  if(!child){reset_client();run_client(5000);_exit(0);}
  waitpid(child,&status,0);assert(WIFSIGNALED(status)&&WTERMSIG(status)==9);
  run_client(4000);
  LOCK();unsigned *bad=br_begin(123,4);bad[0]=6000;bad[1]=6000^0x12345678;bad[2]=6007;bad[3]=6009;
  assert(br_sync(&reply)==0);UNLOCK();
  /* EPERM means a live owner, not an abandoned transaction. */
  registers[17]=1;
  child=fork();assert(child>=0);
  if(!child){
    registers[18]=getpid();registers[16]=1;
    __atomic_store_n(shared_owner,(unsigned)getpid(),__ATOMIC_RELEASE);
    __atomic_store_n(registers+19,1,__ATOMIC_RELEASE);
    usleep(100000);registers[16]=0;
    __atomic_store_n(shared_owner,0,__ATOMIC_RELEASE);_exit(0);
  }
  while(!__atomic_load_n(registers+19,__ATOMIC_ACQUIRE))sched_yield();
  run_client(7000);waitpid(child,&status,0);assert(WIFEXITED(status)&&WEXITSTATUS(status)==0);
  return 0;
}
'''

@unittest.skipUnless(shutil.which("clang"), "clang is needed for bridge process checks")
class BridgeProcessesTest(unittest.TestCase):
    def test_independent_process_batches_and_replies(self):
        shim = Path(__file__).resolve().parents[1] / "src/shim"
        source = (shim / "bridge.c").read_text()
        # QEMU completes this MMIO store synchronously. Model that boundary only;
        # all queue allocation, ownership and reply handling is production code.
        self.assertEqual(source.count("R[0]=n;"), 1)
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp)
            (root/"bridge-under-test.c").write_text(source.replace("R[0]=n;", "submit(n);"))
            (root/"main.c").write_text(HARNESS)
            result=subprocess.run(["clang","-w","-D_FORTIFY_SOURCE=0","-fsanitize=address","-I",str(shim),str(root/"main.c"),"-o",str(root/"check")],capture_output=True,text=True)
            self.assertEqual(result.returncode,0,result.stderr)
            result=subprocess.run([str(root/"check")],capture_output=True,text=True,timeout=10)
            self.assertEqual(result.returncode,0,result.stderr)

if __name__=="__main__": unittest.main()
