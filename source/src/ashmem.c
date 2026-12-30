/* Goggles 2's kernel (4.9) has /dev/ashmem, the emulator's (6.8) doesn't. Loaded into every program of the pretend Goggles 2: opening it gives an ordinary memory file, and setting its size works. */
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <unistd.h>
#define API __attribute__((visibility("default")))
static int op(int d, const char *p, int fl, int mode) {
    if (p && !strcmp(p, "/dev/ashmem")) return (int)syscall(__NR_memfd_create, "ashmem", fl & O_CLOEXEC ? 1 : 0);
    return (int)syscall(__NR_openat, d, p, fl | O_LARGEFILE, mode);
}
#define MODE int m = 0; if (fl & (O_CREAT | O_TMPFILE)) { va_list a; va_start(a, fl); m = va_arg(a, int); va_end(a); }
API int open(const char *p, int fl, ...) { MODE return op(AT_FDCWD, p, fl, m); }
API int open64(const char *p, int fl, ...) { MODE return op(AT_FDCWD, p, fl, m); }
API int openat(int d, const char *p, int fl, ...) { MODE return op(d, p, fl, m); }
API int __open_2(const char *p, int fl) { return op(AT_FDCWD, p, fl, 0); }
API int ioctl(int fd, int req, ...) {
    va_list a; va_start(a, req); void *x = va_arg(a, void *); va_end(a);
    unsigned r = (unsigned)req; if (r >> 8 == 0x410077 || r >> 8 == 0x400877 || r >> 8 == 0x77) { char l[32], n[64] = "";                     /* only ashmem's own kind of question */
        strcpy(l, "/proc/self/fd/"); char t[12]; int k = 0, v = fd; do t[k++] = (char)('0' + v % 10); while (v /= 10); int j = 14; while (k) l[j++] = t[--k]; l[j] = 0;
        ssize_t q = readlink(l, n, sizeof n - 1); if (q > 0 && !strncmp(n, "/memfd:ashmem", 13)) switch (r & 255) { case 3: return ftruncate(fd, (off_t)(size_t)x); case 4: return (int)lseek(fd, 0, SEEK_END); default: return 0; } }
    return (int)syscall(__NR_ioctl, fd, req, x);
}
