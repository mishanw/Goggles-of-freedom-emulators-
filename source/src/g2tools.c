/* Stand-ins for two programs that Tinkerglass's start on Goggles 2 calls: "busybox devmem" on the emulator's pretend memory, and runcon, which here
 * starts the program without changing its SELinux label (there is no DJI policy to have labels from). */
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
int main(int c, char **v) {
    const char *me = strrchr(v[0], '/'); me = me ? me + 1 : v[0];
    if (!strcmp(me, "runcon")) { if (c < 3) return 1; execvp(v[2], v + 2); perror(v[2]); return 127; }
    if (c < 3 || strcmp(v[1], "devmem")) { fprintf(stderr, "emulator: busybox %s is not imitated\n", c > 1 ? v[1] : ""); return 127; }
    int w = c > 3 ? atoi(v[3]) : 32; if (w != 8 && w != 16 && w != 32 && w != 64) return 1;
    int f = open("/dev/mem", O_RDWR | O_CLOEXEC); uint64_t x = 0; off_t a = (off_t)strtoull(v[2], 0, 0); if (f < 0) { perror("/dev/mem"); return 1; }
    if (c > 4) { x = strtoull(v[4], 0, 0); return pwrite(f, &x, (size_t)w / 8, a) == w / 8 ? 0 : 1; }
    if (pread(f, &x, (size_t)w / 8, a) != w / 8) return 1; printf("0x%0*llX\n", w / 4, (unsigned long long)x); return 0;
}
