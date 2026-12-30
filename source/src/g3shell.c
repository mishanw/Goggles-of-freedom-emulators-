/* The emulator's cable: a root shell over a virtio console. One line in: "<timeout s> <command>"; out: the output, then "\x01<exit>\n". */
#define _GNU_SOURCE
#include <errno.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static void out(int fd, const char *p, size_t n) { while (n) { ssize_t w = write(fd, p, n); if (w <= 0) { usleep(1000); continue; } p += w; n -= (size_t)w; } }
int main(void) {
    int c = open("/dev/hvc0", O_RDWR | O_CLOEXEC); struct termios t; tcgetattr(c, &t); cfmakeraw(&t); tcsetattr(c, TCSANOW, &t);
    static char line[65536]; size_t n = 0; out(c, "\x02", 1);
    for (;;) {
        char ch; if (read(c, &ch, 1) != 1) { usleep(100000); continue; }
        if (ch != '\n') { if (n < sizeof line - 1) line[n++] = ch; continue; }
        line[n] = 0; n = 0; char *cmd; double lim = strtod(line, &cmd); if (*cmd) cmd++;
        int p[2]; pipe2(p, O_CLOEXEC); pid_t pid = fork();
        if (!pid) { setsid(); umask(0); int nul = open("/dev/null", O_RDONLY); dup2(nul, 0); dup2(p[1], 1); dup2(p[1], 2); execl("/system/bin/sh", "sh", "-c", cmd, (char *)NULL); _exit(127); }
        close(p[1]); double end = now() + lim; char b[8192]; int st = 0, done = 0;
        for (;;) {
            struct pollfd f = { p[0], POLLIN, 0 }; int r = poll(&f, 1, 50);
            if (r > 0) { ssize_t k = read(p[0], b, sizeof b); if (k > 0) { out(c, b, (size_t)k); continue; } }
            if (!done && waitpid(pid, &st, WNOHANG) == pid) { done = 1; continue; }
            if (done && r <= 0) break;                       /* it ended; children it left keep the pipe */
            if (done && r > 0) break;
            if (now() > end) { kill(-pid, SIGKILL); waitpid(pid, &st, 0); st = 124 << 8; break; }
        }
        close(p[0]); int k = snprintf(b, sizeof b, "\x01%d\n", WIFSIGNALED(st) ? 128 + WTERMSIG(st) : WEXITSTATUS(st)); out(c, b, (size_t)k);
    }
}
