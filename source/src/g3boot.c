/* PID 1, first stage: no C library at all, so it needs nothing. Mounts /proc, then hands over to g3init (bionic). */
static long sc(long n, long a, long b, long c, long d, long e) {
    register long x8 __asm__("x8") = n, x0 __asm__("x0") = a, x1 __asm__("x1") = b, x2 __asm__("x2") = c, x3 __asm__("x3") = d, x4 __asm__("x4") = e;
    __asm__ volatile("svc 0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4) : "memory", "cc"); return x0;
}
#define P(s) ((long)(s))
void _start(void) {
    sc(40, P("proc"), P("/proc"), P("proc"), 0, 0);                          /* mount */
    long fd = sc(56, -100, P("/dev/console"), 2, 0, 0);                      /* openat, read and write */
    if (fd >= 0) for (long i = 0; i < 3; i++) if (i != fd) sc(24, fd, i, 0, 0, 0);     /* dup3 */
    char *a[2], *e[5]; a[0] = "/system/bin/g3init"; a[1] = 0;
    e[0] = "PATH=/sbin:/system/sbin:/system/bin:/system/xbin:/odm/bin:/vendor/bin:/vendor/xbin"; e[1] = "ANDROID_ROOT=/system"; e[2] = "ANDROID_DATA=/data"; e[3] = "HOME=/"; e[4] = 0;
    sc(221, P(a[0]), P(a), P(e), 0, 0);                                      /* execve */
    sc(64, 2, P("g3boot: cannot run g3init\n"), 26, 0, 0); for (;;) sc(73, 0, 0, 0, 0, 0);
}
