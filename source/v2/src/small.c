/* Small stand-ins in one program, by name:
 *   dji_mb_ctrl   passes radio commands on to v2radio
 *   insmod        can't run the goggles' own kind of kernel module; for sdrring (Tinker V2) it loads the emulator's module of that name instead
 *   busybox       the real busybox, but "md5sum" of the pretend radio firmware answers with the fingerprint written in it */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <unistd.h>
static void note(const char *a, const char *b) { char t[400]; int n = snprintf(t, sizeof t, "<4>g3: %s%s\n", a, b), f = open("/dev/kmsg", O_WRONLY); if (f >= 0) { (void)!write(f, t, (size_t)n); close(f); } }
static int mb(int c, char **v) {
    const char *cmd = "", *set = "", *ack = "1", *load = ""; for (int i = 1; i < c; i++) { if (v[i][0] == '-' && i + 1 < c) { if (v[i][1] == 'c') cmd = v[i + 1]; if (v[i][1] == 's') set = v[i + 1]; if (v[i][1] == 'a') ack = v[i + 1]; i++; } else load = v[i]; }
    if (strtol(set, 0, 0) != 9 || !*load) { note("dji_mb_ctrl: only radio commands (-s 9) are imitated", ""); return 1; }
    char t[300]; int n = snprintf(t, sizeof t, "%lx %s\n", strtol(cmd, 0, 0), load), f = open("/dev/g3/radio", O_WRONLY | O_NONBLOCK); if (f < 0) { note("dji_mb_ctrl: no radio: ", strerror(errno)); return 1; } (void)!write(f, t, (size_t)n); close(f);
    if (strcmp(ack, "0")) { sleep(6); puts("timeout"); return 1; } return 0;      /* the radio never answers these; a real one waits about 6 s for it (Tinker V2) */
}
static int ins(const char *p) {
    static uint8_t b[262144]; int f = open(p, O_RDONLY); ssize_t n = f < 0 ? -1 : read(f, b, sizeof b); if (n < 64) { fprintf(stderr, "insmod: can't read %s: %s\n", p, strerror(errno)); return 1; } close(f);
    static const char ver[] = "vermagic=4.9.130-rt125-647248-g7084ccf23c3c SMP preempt mod_unload ARMv7 p2v8 ";
    if (memcmp(b, "\177ELF\1\1\1", 7) || b[18] != 40) { fprintf(stderr, "insmod: %s: Exec format error\n", p); return 1; }
    if (!memmem(b, (size_t)n, ver, sizeof ver)) { note("insmod: made for another kernel, the real goggles refuse it: ", p); fprintf(stderr, "insmod: %s: Exec format error\n", p); return 1; }
    if (!memmem(b, (size_t)n, "/dev/sdrring", 12) && !memmem(b, (size_t)n, "sdrring", 7)) { note("insmod: the emulator can't run this kernel module: ", p); fprintf(stderr, "insmod: not possible in the emulator\n"); return 1; }
    f = open("/system/lib/modules/sdrring-emulator.ko", O_RDONLY | O_CLOEXEC); if (f < 0 || syscall(379 /* finit_module */, f, "", 0)) { fprintf(stderr, "insmod: %s\n", strerror(errno)); return 1; }
    note("insmod: the mod's kernel module was NOT run, the emulator's own sdrring took its place: ", p); return 0;
}
static int md5(char **v) {
    static char b[8192]; size_t n = 0; ssize_t r; while (n < sizeof b && (r = read(0, b + n, sizeof b - n)) > 0) n += (size_t)r;
    static const char tag[] = "EMULATOR STAND-IN, no radio firmware. fingerprint="; if (n >= 100 && !memcmp(b, tag, sizeof tag - 1)) { printf("%.32s  -\n", b + sizeof tag - 1); return 0; }
    int p[2]; if (pipe(p)) return 1; pid_t k = fork(); if (!k) { close(p[0]); for (;;) { for (size_t a = 0; a < n;) { r = write(p[1], b + a, n - a); if (r <= 0) _exit(0); a += (size_t)r; } r = read(0, b, sizeof b); if (r <= 0) _exit(0); n = (size_t)r; } }
    dup2(p[0], 0); close(p[0]); close(p[1]); execv("/opt/bin/busybox.real", v); return 127;
}
int main(int c, char **v) {
    const char *me = strrchr(v[0], '/'); me = me ? me + 1 : v[0]; if (!strcmp(me, "dji_mb_ctrl")) return mb(c, v); if (!strcmp(me, "insmod")) return c > 1 ? ins(v[1]) : 1;
    if (c == 2 && !strcmp(v[1], "md5sum")) return md5(v); execv("/opt/bin/busybox.real", v); perror("busybox"); return 127;
}
