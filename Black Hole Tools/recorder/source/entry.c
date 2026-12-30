/*
 * entry.c: the start piece of the Black Hole Recorder. Loaded with DJI's menu program. Once a second it looks which
 * known mod has the radio and starts or stops the recorder (recorder.c, a process of its own) to match the settings.
 *
 * The recorder ends when our end of its socket closes: on purpose, or because the menu program is gone. So none can be
 * left behind.
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "tg.h"
#include "black_hole.h"

TG_MOD("black_hole");

#ifndef BH_TICK_MS                  /* the computer test runs on a faster clock */
#define BH_TICK_MS 1000
#endif
#define RETRY_TICKS 10              /* longer than tgd takes to stop the programs before a restart of the menu */
#define STEADY_TICKS 60             /* ran this long: earlier failures don't count */
#define MAX_FAILS 3

static const tg_host *H;
static char g_bin[300], g_data[300], g_log[320], g_analog[300], g_ofdm[300], g_fpvos[300];
static atomic_int g_reread = 1;

/* A mod's lock file, held while it runs. Analog and OpenOFDM look at their own the same way, and try again if a look
 * was in the way of their start. */
static int lock_held(const char *path) {
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return 0;
    int held = flock(fd, LOCK_SH | LOCK_NB) != 0 && errno == EWOULDBLOCK;
    close(fd);
    return held;
}

static int radio_now(void) {
    if (lock_held(g_analog)) return BH_ANALOG;
    if (lock_held(g_ofdm)) return BH_OPENOFDM;
    if (access(g_fpvos, F_OK) == 0) return BH_FPVOS;
    return BH_DJI;
}

/* Our end of the socket, or -1. Not a child of the menu program (forked twice), without its preloads and files. */
static int recorder_start(void) {
    extern char **environ;
    static char *env[256];
    int n = 0, sv[2];
    for (int i = 0; environ[i] && n < 255; i++)
        if (strncmp(environ[i], "LD_PRELOAD=", 11)) env[n++] = environ[i];
    env[n] = NULL;
    char *argv[] = { g_bin, g_data, NULL };
    if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sv) < 0) return -1;
    pid_t pid = fork();
    if (pid == 0) {
        if (fork() != 0) _exit(0);
        setsid();
        int nul = open("/dev/null", O_RDWR), out = open(g_log, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (out < 0) out = nul;
        dup2(sv[1], 0); dup2(out, 1); dup2(out, 2);
        for (int fd = 3; fd < 1024; fd++) close(fd);
        execve(g_bin, argv, env);
        _exit(127);
    }
    close(sv[1]);
    if (pid < 0) { close(sv[0]); return -1; }
    while (waitpid(pid, NULL, 0) < 0 && errno == EINTR) {}
    return sv[0];
}

static int recorder_gone(int fd) {      /* it never sends anything: the end is the only thing to read */
    char b;
    ssize_t r = recv(fd, &b, 1, MSG_DONTWAIT);
    return r == 0 || (r < 0 && errno != EAGAIN && errno != EINTR);
}

static int setting(const char *key) {
    char v[8] = "";
    H->cfg_get(NULL, key, v, sizeof v);
    return v[0] == '1' || v[0] == 't';
}

static void *watch(void *arg) {
    (void)arg;
    char record[32] = "";
    int dji = 0, analog = 0, looks = 0, looks_told = -1, fd = -1, told = 0, fails = 0;
    long tick = 0, started = 0, next = 0;
    for (;; tick++) {
        struct timespec ts = { BH_TICK_MS / 1000, BH_TICK_MS % 1000 * 1000000L };
        nanosleep(&ts, NULL);
        if (atomic_exchange(&g_reread, 0)) {
            if (H->cfg_get(NULL, "record", record, sizeof record) < 0) record[0] = 0;
            dji = setting("with_dji"); analog = setting("with_analog"); looks = setting("looks");
            fails = 0; next = tick;
        }
        if (fd >= 0 && recorder_gone(fd)) {
            close(fd); fd = -1;
            fails = tick - started >= STEADY_TICKS ? 1 : fails + 1;
            next = tick + RETRY_TICKS;
            TG_LOG(H, TG_WARN, "the recorder ended by itself%s", fails >= MAX_FAILS ? "; not starting it again" : "");
        }
        if (record[0] != 'W' && strncmp(record, "On", 2) && fd < 0) continue;      /* off: nothing to look at */
        const int now = radio_now(), want = bh_wanted(record, dji, analog, now);
        if (!want && fd >= 0) { close(fd); fd = -1; TG_LOG(H, TG_INFO, "stopped (%s)", bh_mod_name(now)); }
        if (want && fd < 0 && fails < MAX_FAILS && tick >= next) {
            fd = recorder_start(); started = tick; told = 0; looks_told = -1;
            if (fd < 0) { fails++; next = tick + RETRY_TICKS; TG_LOG(H, TG_ERROR, "cannot start the recorder: %s", strerror(errno)); }
            else TG_LOG(H, TG_INFO, "recording (%s)", bh_mod_name(now));
        }
        if (fd >= 0 && told != now) {
            const char b = (char)now;
            if (send(fd, &b, 1, MSG_NOSIGNAL | MSG_DONTWAIT) == 1) told = now;
        }
        if (fd >= 0 && looks_told != looks) {
            const char b = looks ? BH_LOOKS_ON : BH_LOOKS_OFF;
            if (send(fd, &b, 1, MSG_NOSIGNAL | MSG_DONTWAIT) == 1) looks_told = looks;
        }
    }
    return NULL;
}

__attribute__((visibility("default"))) void tg_mod_changed(int what) {
    if (what & TG_CHANGED_CONFIG) atomic_store(&g_reread, 1);
}

static int in_dir(int kind, const char *mod, const char *file, char *out, size_t n) {
    char dir[256];
    if (H->path(kind, mod, dir, sizeof dir) <= 0) return -1;
    int k = snprintf(out, n, "%s%s%s", dir, *file ? "/" : "", file);
    return k > 0 && (size_t)k < n ? 0 : -1;
}

__attribute__((visibility("default"))) int tg_mod_init(const tg_host *host) {
    H = host;
    if (in_dir(TG_PATH_KIND_FILES, NULL, "bin/recorder", g_bin, sizeof g_bin) || in_dir(TG_PATH_KIND_DATA, NULL, "", g_data, sizeof g_data) ||
        in_dir(TG_PATH_KIND_RUN, NULL, "recorder.log", g_log, sizeof g_log)) return -1;
    /* Analog keeps its lock in its data folder, the other two in their run folders */
    in_dir(TG_PATH_KIND_DATA, "analog", "service.lock", g_analog, sizeof g_analog);
    in_dir(TG_PATH_KIND_RUN, "open_ofdm", "view.lock", g_ofdm, sizeof g_ofdm);
    in_dir(TG_PATH_KIND_RUN, "fpvos", "radio", g_fpvos, sizeof g_fpvos);
    pthread_t th;
    if (pthread_create(&th, NULL, watch, NULL) != 0) return -1;
    pthread_detach(th);
    return 0;
}
