/* Loaded into every program of the pretend radio's shell. The radio programs that a mod uploads are made for the real radio chip (32-bit, reading its memory): starting one by name starts
 * the emulator's stand-in of the same name instead. The uploaded file has to be there and be allowed to run, as on the real one.   SPDX: MIT */
#define _GNU_SOURCE
#include <errno.h>
#include <string.h>
#include <sys/syscall.h>
#include <unistd.h>
__attribute__((visibility("default"))) int execve(const char *p, char *const v[], char *const e[]) {
    const char *b = p ? strrchr(p, '/') : 0, *q = p; b = b ? b + 1 : p;
    if (p && strncmp(p, "/sbin/", 6) && !access(p, X_OK)) { if (!strcmp(b, "pigeon_tune")) q = "/sbin/pigeon_tune"; else if (!strcmp(b, "pigeon_iq_direct")) q = "/sbin/pigeon_iq_direct"; else if (!strcmp(b, "pigeon_raw4")) q = "/sbin/pigeon_raw4"; }
    return (int)syscall(__NR_execve, q, v, e);
}
