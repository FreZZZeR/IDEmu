/* PRIVATE emulator inspection helper: no tracing, writes or process control. */
#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

int main(int argc, char **argv) {
    char path[64], *end;
    long pid;
    int fd, i;
    if (argc<3) {
        fprintf(stderr,"Usage: %s pid address... (addresses accept 0x hex)\n",argv[0]);
        return 2;
    }
    errno=0; pid=strtol(argv[1],&end,10);
    if (errno || !argv[1][0] || *end || pid<=0 || pid>INT_MAX) {
        fprintf(stderr,"Invalid pid: %s\n",argv[1]);return 2;
    }
    snprintf(path,sizeof path,"/proc/%ld/as",pid);
    fd=open(path,O_RDONLY);
    if (fd<0) {perror(path);return 1;}
    for (i=2;i<argc;i++) {
        unsigned long long address;
        unsigned char bytes[4];
        uint32_t value;
        ssize_t n;
        errno=0;address=strtoull(argv[i],&end,0);
        if (errno || !argv[i][0] || *end || argv[i][0]=='-' || address>UINT32_MAX-3u) {
            fprintf(stderr,"Invalid 32-bit word address: %s\n",argv[i]);
            close(fd);return 2;
        }
        do {n=pread(fd,bytes,sizeof bytes,(off_t)address);} while (n<0 && errno==EINTR);
        if (n!=(ssize_t)sizeof bytes) {
            if (n<0) fprintf(stderr,"pread 0x%08lx: %s\n",(unsigned long)address,strerror(errno));
            else fprintf(stderr,"pread 0x%08lx: short read %ld/4\n",(unsigned long)address,(long)n);
            close(fd);return 1;
        }
        value=(uint32_t)bytes[0]|((uint32_t)bytes[1]<<8)|((uint32_t)bytes[2]<<16)|((uint32_t)bytes[3]<<24);
        printf("0x%08lx 0x%08lx\n",(unsigned long)address,(unsigned long)value);
    }
    if (close(fd)<0) {perror("close");return 1;}
    return 0;
}
