/* PRIVATE emulator fixture: every reading is synthetic, not a vehicle capture.
 * Bind only 192.0.2.1, which the test owner must alias on guest lo0.
 * No VIN or actuation consent is provided. All writes/routines/clears fail.
 * Only 2C F303 volatile measurement-slot setup is supported for N57 readers.
 */
#define _POSIX_C_SOURCE 200809L
#include <arpa/inet.h>
#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
#include <time.h>

struct measurement { unsigned did, width; uint32_t raw; };
static const struct measurement values[] = {
    {0x5955,2,1600}, {0x4c14,2,0}, {0x4841,2,25122}, {0x4cf0,2,32768},
    {0x4746,2,39321}, {0x461b,2,19000}, {0x4846,2,2931},
    {0x4517,2,19000}, {0x5242,2,14500}, {0x47dc,2,1000},
    {0x50a6,2,2931}, {0x44be,2,1000}, {0x44f8,2,22000},
    {0x44bf,4,1500000}, {0x44ef,2,16000}, {0x44f2,2,18000},
    {0x48a5,2,28000}, {0x4843,2,18500}, {0x42c8,2,25122},
    {0x45d4,2,36000}, {0x4458,2,25000}, {0x464c,2,32768}
};
static unsigned index_value=0x0f1f70; /* non-identifying observed DDE SGBD index */

static const struct measurement *lookup(unsigned did) {
    unsigned i;
    for (i=0;i<sizeof values/sizeof values[0];i++)
        if (values[i].did==did) return values+i;
    return NULL; /* AdBlue 5306 intentionally unavailable, as in the parked check. */
}

struct slot { unsigned count; unsigned did[2]; };

static unsigned uds(unsigned ecu, const unsigned char *q, unsigned n,
                    struct slot *slot, unsigned char *r) {
    unsigned did;
    r[0]=0x7f; r[1]=n?q[0]:0; r[2]=0x31;
    if (!n) return 3;
    /* Refuse every service capable of lasting or actuating changes, including 2E. */
    if (q[0]==0x14 || q[0]==0x2e || q[0]==0x2f || q[0]==0x31) {
        r[2]=0x33; return 3;
    }
    if (ecu==0x12 && n==3 && q[0]==0x19 && q[1]==2) {
        static const unsigned char records[]={0x12,0x34,0x56,0x2f,0x0a,0xbc,0xde,0x08,
            0x65,0x43,0x21,0x08,0x24,0x68,0x10,0x04,0x10,0x20,0x30,0x01};
        static const unsigned char long_records[]={0x10,0x02,0x13,0x2f,0x10,0x02,0x17,0x04,
            0x10,0x02,0x29,0x08,0x10,0x3,0x04,0x04};
        unsigned count=5;
        if (access("/var/fixture-codes-zero",F_OK)==0) count=0;
        else if (access("/var/fixture-codes-three",F_OK)==0) count=3;
        else if (access("/var/fixture-codes-four",F_OK)==0 || access("/var/fixture-codes-long",F_OK)==0) count=4;
        memcpy(r,"\x59\x02\xff",3);
        memcpy(r+3,access("/var/fixture-codes-long",F_OK)==0 ? long_records : records,count*4);
        return 3+count*4;
    }
    if (n==3 && q[0]==0x22) {
        did=((unsigned)q[1]<<8)|q[2];
        r[0]=0x62; r[1]=q[1]; r[2]=q[2];
        if (did==0xf150) {
            unsigned index=ecu==0x12?index_value:ecu==0x18?0x0f14b0:
                           ecu==0x29?0x0f1860:ecu==0x19?0x0f1480:0;
            if (ecu==0x12 && access("/var/fixture-wrong-pin",F_OK)==0) index++;
            if (index) {r[3]=(unsigned char)(index>>16);r[4]=(unsigned char)(index>>8);r[5]=(unsigned char)index;return 6;}
        } else if (ecu==0x12 && did==0xf303 && slot->count) {
            unsigned index, offset=3;
            for (index=0;index<slot->count;index++) {
                const struct measurement *v=lookup(slot->did[index]);
                unsigned i;
                uint32_t raw;
                if (!v) break;
                raw=v->raw;
                if (v->did==0x464c) {
                    if (access("/var/fixture-relative-quarter",F_OK)==0) raw=16384;
                    if (access("/var/fixture-relative-invalid",F_OK)==0) raw=65535;
                }
                if (v->did==0x5955) {
                    if (access("/var/fixture-rpm-warning",F_OK)==0) raw=9400;
                    if (access("/var/fixture-rpm-strong",F_OK)==0) raw=9800;
                }
                /* Optional local-only changing trace, never sourced from a vehicle. */
                if (access("/var/fixture-vary",F_OK)==0 && (v->did==0x5955 || v->did==0x48a5)) {
                    struct timespec ts;
                    uint64_t ticks;
                    clock_gettime(CLOCK_MONOTONIC,&ts);
                    ticks=((uint64_t)ts.tv_sec*1000+(unsigned)ts.tv_nsec/1000000)/100;
                    raw=v->did==0x5955 ? 1600+(ticks%80)*100 : 24000+(ticks%40)*100;
                }
                for(i=0;i<v->width;i++)r[offset+i]=(unsigned char)(raw>>(8*(v->width-1-i)));
                offset+=v->width;
            }
            if (index==slot->count) return offset;
        } else if (ecu==0x18 && did==0xda12) {
            memcpy(r+3,"\x00\x83",2); return 5;
        } else if (ecu==0x18 && did==0x4306) {
            r[3]=8; return 4; /* selector P, not actual-gear substitution */
        } else if (ecu==0x18 && did==0xda27) {
            memcpy(r+3,"\x00\x01\x00\x00\x00\x00",6); return 9;
        } else if (ecu==0x29 && did==0xdbe1) {
            r[3]=1; return 4;
        } else if (ecu==0x19 && did==0x4002) {
            memcpy(r+3,"\x09\xc4\x20\x0f",4); return 7;
        }
        /* F190/VIN deliberately unsupported: never satisfy ownership consent. */
    }
    if (ecu==0x12 && n==4 && !memcmp(q,"\x2c\x03\xf3\x03",4)) {
        memset(slot,0,sizeof *slot); memcpy(r,"\x6c\x03\xf3\x03",4); return 4;
    }
    if (ecu==0x12 && (n==8 || n==12) && !memcmp(q,"\x2c\x01\xf3\x03",4)) {
        struct slot next={0,{0,0}};
        unsigned offset;
        for (offset=4;offset<n;offset+=4) {
            const struct measurement *v=lookup(((unsigned)q[offset]<<8)|q[offset+1]);
            if (v && v->did==0x464c && access("/var/fixture-relative-refuse",F_OK)==0) break;
            if (!v || q[offset+2]!=1 || q[offset+3]!=v->width ||
                (next.count && next.did[0]==v->did)) break;
            next.did[next.count++]=v->did;
        }
        if (!slot->count && offset==n) {
            *slot=next; memcpy(r,"\x6c\x01\xf3\x03",4); return 4;
        }
    }
    r[0]=0x7f; r[1]=q[0]; r[2]=0x31; return 3;
}

static int transfer(int fd, unsigned char *p, unsigned n, int write_mode) {
    while(n) {
        ssize_t k=write_mode?send(fd,p,n,0):recv(fd,p,n,0);
        if(k<0 && errno==EINTR) continue;
        if(k<=0) return 0;
        p+=k; n-=(unsigned)k;
    }
    return 1;
}

static void serve(int fd) {
    struct slot slot={0,{0,0}};
    for (;;) {
        unsigned char h[6],q[2048],r[2048],wire[2060];
        uint32_t n;
        unsigned ctrl,rn,i;
        if(!transfer(fd,h,6,0)) break;
        n=((uint32_t)h[0]<<24)|((uint32_t)h[1]<<16)|((uint32_t)h[2]<<8)|h[3];
        ctrl=((unsigned)h[4]<<8)|h[5];
        if(n>sizeof q || !transfer(fd,q,n,0)) break;
        if(ctrl!=1 || n<3 || q[0]!=0xf4) break;
        rn=uds(q[1],q+2,n-2,&slot,r);
        printf("fixture pid=%ld ecu=%02x q=",(long)getpid(),q[1]);
        for(i=2;i<n;i++) printf("%02x",q[i]);
        printf(" r=");for(i=0;i<rn;i++) printf("%02x",r[i]);printf("\n");fflush(stdout);
        memset(wire,0,6);wire[3]=(unsigned char)(rn+2);wire[5]=1;
        wire[6]=q[1];wire[7]=0xf4;memcpy(wire+8,r,rn);
        if(!transfer(fd,wire,rn+8,1)) break;
    }
    close(fd);
}

static int self_test(void) {
    struct slot slot={0,{0,0}};
    unsigned n;
    unsigned char r[64];
#define CHECK(q,expected) do { \
    n=uds(0x12,(const unsigned char *)(q),sizeof(q)-1,&slot,r); \
    if(n!=sizeof(expected)-1 || memcmp(r,expected,n)) return 1; \
} while(0)
    CHECK("\x22\xf1\x50","\x62\xf1\x50\x0f\x1f\x70");
    CHECK("\x2c\x03\xf3\x03","\x6c\x03\xf3\x03");
    CHECK("\x2c\x01\xf3\x03\x59\x55\x01\x02","\x6c\x01\xf3\x03");
    CHECK("\x22\xf3\x03","\x62\xf3\x03\x06\x40");
    CHECK("\x2c\x01\xf3\x03\x59\x55\x01\x02\x4c\x14\x01\x02","\x7f\x2c\x31");
    CHECK("\x2c\x03\xf3\x03","\x6c\x03\xf3\x03");
    CHECK("\x22\xf3\x03","\x7f\x22\x31");
    CHECK("\x2c\x01\xf3\x03\x59\x55\x01\x02\x4c\x14\x01\x03","\x7f\x2c\x31");
    CHECK("\x22\xf3\x03","\x7f\x22\x31");
    CHECK("\x2c\x01\xf3\x03\x59\x55\x01\x02\x4c\x14\x01\x02","\x6c\x01\xf3\x03");
    CHECK("\x22\xf3\x03","\x62\xf3\x03\x06\x40\x00\x00");
    CHECK("\x2c\x03\xf3\x03","\x6c\x03\xf3\x03");
    CHECK("\x2c\x01\xf3\x03\x59\x55\x01\x02\x4c\x14\x01","\x7f\x2c\x31");
    CHECK("\x2c\x01\xf3\x03\x59\x55\x01\x02\x59\x55\x01\x02","\x7f\x2c\x31");
    CHECK("\x2c\x01\xf3\x03\x59\x55\x01\x02\x4c\x14\x01\x02\x48\xa5\x01\x02","\x7f\x2c\x31");
    CHECK("\x2c\x01\xf3\x03\x48\xa5\x01\x02","\x6c\x01\xf3\x03");
    CHECK("\x22\xf3\x03","\x62\xf3\x03\x6d\x60");
    CHECK("\x2c\x03\xf3\x03","\x6c\x03\xf3\x03");
    CHECK("\x2c\x01\xf3\x03\x46\x4c\x01\x02","\x6c\x01\xf3\x03");
    CHECK("\x22\xf3\x03","\x62\xf3\x03\x80\x00");
    CHECK("\x22\xf1\x90","\x7f\x22\x31");
    CHECK("\x14\xff\xff\xff","\x7f\x14\x33");
    CHECK("\x2e\xdb\xe1\x00","\x7f\x2e\x33");
    CHECK("\x2f\x01","\x7f\x2f\x33");
    CHECK("\x31\x01","\x7f\x31\x33");
#undef CHECK
    puts("synthetic gateway self-test passed");return 0;
}

int main(int argc,char **argv) {
    struct sockaddr_in address;
    int fd,yes=1;
    if(argc==2 && !strcmp(argv[1],"--self-test")) return self_test();
    if(argc!=1) {fprintf(stderr,"Usage: %s [--self-test]\n",argv[0]);return 2;}
    signal(SIGPIPE,SIG_IGN);signal(SIGCHLD,SIG_IGN);
    fd=socket(AF_INET,SOCK_STREAM,0);
    if(fd<0) {perror("socket");return 1;}
    setsockopt(fd,SOL_SOCKET,SO_REUSEADDR,&yes,sizeof yes);
    memset(&address,0,sizeof address);address.sin_family=AF_INET;
    address.sin_port=htons(6801);inet_pton(AF_INET,"192.0.2.1",&address.sin_addr);
    if(bind(fd,(struct sockaddr *)&address,sizeof address)<0 || listen(fd,8)<0) {
        perror("bind/listen 192.0.2.1:6801 (alias on guest lo0 required)");return 1;
    }
    puts("SYNTHETIC fixture ONLY at 192.0.2.1:6801; no VIN; all actuation rejected");fflush(stdout);
    for(;;) {
        int client=accept(fd,NULL,NULL);
        pid_t child;
        if(client<0) {if(errno==EINTR)continue;perror("accept");return 1;}
        child=fork();
        if(child==0) {close(fd);serve(client);return 0;}
        close(client);
        if(child<0) perror("fork");
    }
}
