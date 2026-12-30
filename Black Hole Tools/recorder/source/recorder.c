/*
 * recorder.c: the Black Hole Recorder. A background program without a display, and it never touches the radio.
 *
 *   recorder DATA_DIR [LOG SHARED_DIR CARD_DIR]      (the last three for the computer tests)
 *
 * Once a second it reads what DJI's system log got since the last look, takes battery, fan and temperature values out of
 * it (nothing else is copied), and writes
 *   SHARED_DIR/latest.csv   the newest value of each reading, renamed into place. Whoever reads it checks t_ms against
 *                           CLOCK_BOOTTIME: more than 3 s old means that the recorder is not running.
 *   DATA_DIR/rec_*.csv      every value, format tgbb-0.2.
 * It starts at the end of the log: values from before its start are not passed off as new. age_ms counts from when a
 * line was read here, up to a second after DJI wrote it.
 *
 * A mod that has the radio can hand in more (black_hole_client.h): the strength of the four antennas, for the same two
 * files, and short looks at their raw signal, which go to CARD_DIR/BlackHole/<session>/look_NNNNNN.iqp + .json on the SD
 * card. The recorder itself never asks the radio for anything.
 *
 * Three threads, so that a slow disk or card holds up nothing else: this one reads and keeps latest.csv; one writes the
 * recording; one writes the looks. What does not fit into their queues is left out, counted and noted in the recording.
 *
 * stdin: one byte per change of what has the radio or of the setting for looks (black_hole.h); its end, SIGTERM or SIGINT
 * stops the recorder.
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/vfs.h>
#include <time.h>
#include <unistd.h>

#ifdef __ANDROID__
#include <sys/system_properties.h>
#endif

#include "black_hole.h"
#include "black_hole_client.h"

#ifndef BH_TICK_MS
#define BH_TICK_MS 1000
#endif
#ifndef BH_FILE_MAX
#define BH_FILE_MAX (8L * 1024 * 1024)      /* about 5 hours */
#endif
#ifndef BH_FILES
#define BH_FILES 20
#endif
#define FREE_MIN (200ULL * 1024 * 1024)     /* leave this much of /data alone */
#define SYNC_TICKS 10                       /* a power cut costs at most this many seconds */
#define READ_MAX (512 * 1024)               /* per look; behind by more: skip, and say so in the recording */
#define LINE_MAX_ 1024
#define STRENGTH_STALE_MS 1000
#ifndef BH_QUEUE
#define BH_QUEUE (24L * 1024 * 1024)        /* memory that looks may hold while the card is busy: 6 looks, 3 s */
#endif
#define LOOK_MAX (16L * 1024 * 1024)
#define LOOK_SLOTS 32
#ifndef BH_CARD_FREE
#define BH_CARD_FREE (1024ULL * 1024 * 1024)        /* leave this much of the SD card for DJI's recordings */
#endif
#define CARD_TICKS 5                        /* look for the card this often */
#define END_WAIT_S 3                        /* for the two writers, at the end */

enum { CHARGE, CHARGING, CURRENT, BTEMP, DUTY, TARGET, RPM, VOLT, E3T, S2, RF, PANEL, N };
static struct { const char *name, *unit; int tenths, stale_ms; int status, value; int64_t at; } M[N] = {
    [CHARGE]   = { "battery_charge", "%", 0, 10000 },      [CHARGING] = { "battery_charging", "bool", 0, 10000 },
    [CURRENT]  = { "battery_current_raw", "raw", 0, 10000 }, [BTEMP]   = { "battery_temp", "degC", 1, 10000 },
    [DUTY]     = { "fan_duty", "%", 0, 5000 },             [TARGET]   = { "fan_target", "%", 0, 5000 },
    [RPM]      = { "fan_speed", "rpm", 0, 5000 },          [VOLT]     = { "battery_voltage", "mV", 0, 5000 },
    [E3T]      = { "dji_e3t_group_temp", "degC", 1, 20000 }, [S2]      = { "dji_s2_group_temp", "degC", 1, 20000 },
    [RF]       = { "dji_rf_group_temp", "degC", 1, 20000 },  [PANEL]   = { "dji_panel_group_temp", "degC", 1, 20000 },
};
enum { NONE, OK, NO_READING };              /* status: nothing yet; a value; DJI wrote 0 for a temperature */
#define HEADER "t_ms,kind,name,value,unit,status,source,age_ms\n"

static volatile sig_atomic_t g_stop;
static void on_stop(int s) { (void)s; g_stop = 1; }

static int64_t boot_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_BOOTTIME, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* ---- the recording ---- */

/* Text goes in blocks from the main thread to the writer. A block can open a new file first and close it last. */
#define BLOCKS 8
typedef struct { int open, close, sync; int64_t t; size_t n; char b[32 * 1024]; } block;
static block RQ[BLOCKS];
static struct {
    const char *dir;
    pthread_mutex_t mu; pthread_cond_t cv;
    unsigned in, out;      /* in: main thread writes it, out: writer reads it; both under mu */
    int end, ended, failed;                 /* under mu */
    /* main thread only */
    int on, mod; long size; long lost; int64_t last;
    /* writer only */
    int fd;
} R = { .mu = PTHREAD_MUTEX_INITIALIZER, .cv = PTHREAD_COND_INITIALIZER, .fd = -1 };
static char g_session[13], g_firmware[96] = "unknown";
static int g_hold;                          /* tests: both writers stand still */

static int put_all(int fd, const char *b, size_t n) {
    while (n) {
        ssize_t w = write(fd, b, n);
        if (w < 0 && errno == EINTR) continue;
        if (w <= 0) { if (!w) errno = ENOSPC; return -1; }
        b += w; n -= (size_t)w;
    }
    return 0;
}

static int rec_free(void) {                 /* blocks not waiting for the writer, the one being filled included */
    pthread_mutex_lock(&R.mu);
    int n = BLOCKS - (int)(R.in - R.out);
    if (R.failed) R.on = 0;
    pthread_mutex_unlock(&R.mu);
    return n;
}

/* Hands the block over. 0: the writer is that far behind; the block stays and may still be filled. */
static int rec_flush(void) {
    block *k = &RQ[R.in % BLOCKS];
    if (!k->n && !k->close && !k->open) return 1;
    if (rec_free() < 2) return 0;
    pthread_mutex_lock(&R.mu);
    R.in++;
    k = &RQ[R.in % BLOCKS];
    k->n = 0; k->open = k->close = k->sync = 0;
    pthread_cond_broadcast(&R.cv);
    pthread_mutex_unlock(&R.mu);
    return 1;
}

__attribute__((format(printf, 1, 2))) static void rec(const char *f, ...) {
    char l[256];
    if (!R.on) return;
    va_list a;
    va_start(a, f);
    int n = vsnprintf(l, sizeof l, f, a);
    va_end(a);
    if (n <= 0 || (size_t)n >= sizeof l) return;
    block *k = &RQ[R.in % BLOCKS];
    if (sizeof k->b - k->n < sizeof l + 128) {          /* room for a line and the note about lost ones */
        if (!rec_flush()) { R.lost++; return; }
        k = &RQ[R.in % BLOCKS];
    }
    if (R.lost) {
        int g = snprintf(k->b + k->n, 128, "%lld,event,gap,lines_lost_%ld,,ok,recorder,\n", (long long)R.last, R.lost);
        k->n += (size_t)g; R.size += g; R.lost = 0;
    }
    memcpy(k->b + k->n, l, (size_t)n);
    k->n += (size_t)n; R.size += n;
}

/* Times in a file never go back: what comes late gets the time of the line before it, and the rest as its age. */
static int64_t rec_time(int64_t t, int64_t *age) {
    int64_t now = t < R.last ? R.last : t;
    *age = now - t;
    return R.last = now;
}

static void rec_event(int64_t t, const char *name, const char *value, const char *source) {
    int64_t age;
    t = rec_time(t, &age);
    rec("%lld,event,%s,%s,,ok,%s,\n", (long long)t, name, value, source);
}

static int ours(const struct dirent *e) {
    size_t n = strlen(e->d_name);
    return n > 8 && !strncmp(e->d_name, "rec_", 4) && !strcmp(e->d_name + n - 4, ".csv");
}

/* The number of the next recording. Removes our own oldest ones beyond BH_FILES - 1. Numbers, because the goggles' clock
 * can be wrong. */
static int rec_next(void) {
    struct dirent **l;
    int n = scandir(R.dir, &l, ours, alphasort), last = 0;
    for (int i = 0; i < n; i++) {
        char p[400];
        if (i == n - 1) last = atoi(l[i]->d_name + 4);
        if (i < n - (BH_FILES - 1)) {
            snprintf(p, sizeof p, "%s/%s", R.dir, l[i]->d_name);
            unlink(p);
        }
        free(l[i]);
    }
    if (n >= 0) free(l);
    return last + 1;
}

/* The version DJI's firmware gives itself, digits and dots only; anything else stays "unknown" */
static void firmware_read(void) {
#ifdef __ANDROID__
    char v[PROP_VALUE_MAX] = "";
    int n = __system_property_get("ro.dji.build.version", v);
    if (n > 0 && strspn(v, "0123456789.") == (size_t)n) snprintf(g_firmware, sizeof g_firmware, "%s", v);
#endif
}

static int meta(char *out, size_t n, long long t) {
    return snprintf(out, n, HEADER "%lld,meta,schema,tgbb-0.2,,ok,recorder,\n%lld,meta,session,%s,,ok,recorder,\n%lld,meta,model,G3,,ok,recorder,\n"
                    "%lld,meta,firmware,%s,,ok,recorder,\n%lld,meta,recorder,black_hole-0.2.0,,ok,recorder,\n", t, t, g_session, t, t, g_firmware, t);
}

static void session_make(void) {            /* one for all files of a session, so that they can be put together again */
    unsigned char id[6] = { 0 };
    int u = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    if (u >= 0) { if (read(u, id, sizeof id) < 0) id[0] = 1; close(u); }
    for (int i = 0; i < 6; i++) snprintf(g_session + 2 * i, 3, "%02x", id[i]);         /* random: says nothing about the goggles */
}

/* writer: a new file, with its first lines */
static int file_open(int64_t t) {
    struct statvfs v;
    char p[400], m[1024];
    const int nr = rec_next();
    if (statvfs(R.dir, &v) == 0 && (unsigned long long)v.f_bavail * v.f_frsize < FREE_MIN) {
        fprintf(stderr, "no recording: under 200 MB free\n");
        return -1;
    }
    snprintf(p, sizeof p, "%s/rec_%06d.csv", R.dir, nr);
    R.fd = open(p, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0644);
    if (R.fd < 0) { fprintf(stderr, "no recording: %s: %s\n", p, strerror(errno)); return -1; }
    return put_all(R.fd, m, (size_t)meta(m, sizeof m, t));
}

static void *rec_writer(void *arg) {
    (void)arg;
    pthread_mutex_lock(&R.mu);
    for (;;) {
        while (R.out == R.in && !R.end) pthread_cond_wait(&R.cv, &R.mu);
        if (R.out == R.in) break;
        block *k = &RQ[R.out % BLOCKS];
        int bad = R.failed;
        pthread_mutex_unlock(&R.mu);
        while (__atomic_load_n(&g_hold, __ATOMIC_RELAXED)) usleep(5000);
        if (!bad) {
            errno = 0;
            bad = (k->open && file_open(k->t) < 0) || (R.fd >= 0 && k->n && put_all(R.fd, k->b, k->n) < 0) || ((k->sync || k->close) && R.fd >= 0 && fdatasync(R.fd) < 0);
            if (bad) fprintf(stderr, "recording ends: %s\n", errno ? strerror(errno) : "no room");    /* full or broken: the live file goes on */
            if ((bad || k->close) && R.fd >= 0) { close(R.fd); R.fd = -1; }
        }
        pthread_mutex_lock(&R.mu);
        if (bad) R.failed = 1;
        R.out++;
    }
    R.ended = 1;
    pthread_cond_broadcast(&R.cv);
    pthread_mutex_unlock(&R.mu);
    return NULL;
}

static void radio_again(int64_t t);

static void rec_open(int64_t t, const char *why) {
    block *k = &RQ[R.in % BLOCKS];
    k->open = 1; k->t = R.last = t;
    R.on = 1; R.size = 0;
    rec_event(t, "start", why, "recorder");
    if (R.mod && R.mod != BH_DJI) rec_event(t, "mod_start", bh_mod_name(R.mod), "mod_status");
    radio_again(t);
}

/* 0: the writer is behind; try again later */
static int rec_close(int64_t t, const char *why) {
    if (!R.on) return 1;
    if (rec_free() < 3 || !rec_flush()) return 0;
    rec_event(t, "stop", why, "recorder");
    RQ[R.in % BLOCKS].close = 1;
    return rec_flush();
}

/* ---- from the mod that has the radio: strength ---- */

enum { MID0, MID1, LFOLD, LBAND, RFOLD, RBAND, LEFT, RIGHT, NA };
static const char *const ANT[NA] = { "rx_middle_0", "rx_middle_1", "rx_left_fold", "rx_left_band", "rx_right_fold", "rx_right_band", "rx_left", "rx_right" };
static struct { int seen, ok; float v; int64_t at; } A[NA];
static struct { int sock, any, sel, gain; uint32_t seq; char mod[12]; } S = { .sock = -1, .sel = -1, .gain = BH_NO_GAIN };

static const char *sel_name(int s) {
    static const char *const n[] = { "left_fold+right_fold", "left_band+right_fold", "left_fold+right_band", "left_band+right_band" };
    return s >= 0 && s < 4 ? n[s] : "unknown";
}

static int id_ok(const char *s) {           /* a mod's id: it ends up in our files */
    size_t n = strnlen(s, 12);
    return n > 0 && n < 12 && strspn(s, "abcdefghijklmnopqrstuvwxyz0123456789_") == n;
}

static void gain_event(int64_t t) {
    char v[16];
    snprintf(v, sizeof v, "%d", S.gain);
    if (S.gain != BH_NO_GAIN) rec_event(t, "rx_gain_db", v, S.mod);
}

static void radio_again(int64_t t) {        /* a new file says again how the switches are */
    if (!S.any) return;
    rec_event(t, "rx_selection", sel_name(S.sel), S.mod);
    gain_event(t);
}

static void strength(const bh_strength *m, int64_t now) {
    char v[40];
    if (m->magic != BH_MAGIC_STRENGTH || !id_ok(m->mod) || (m->selection > 3 && m->selection != BH_SELECTION_UNKNOWN)) return;
    if (m->t_ms > now + 50 || m->t_ms < now - 10000) return;
    const int fresh = !S.any || strcmp(S.mod, m->mod);
    if (!fresh && m->seq != S.seq && m->seq > S.seq) {
        snprintf(v, sizeof v, "strength_lost_%u", m->seq - S.seq);
        rec_event(m->t_ms, "gap", v, "recorder");
    }
    S.seq = m->seq + 1;
    if (fresh) { snprintf(S.mod, sizeof S.mod, "%s", m->mod); S.any = 1; S.sel = -1; S.gain = BH_NO_GAIN; }
    if (S.sel != m->selection) { S.sel = m->selection; rec_event(m->t_ms, "rx_selection", sel_name(S.sel), S.mod); }
    if (S.gain != m->gain_db) { S.gain = m->gain_db; gain_event(m->t_ms); }
    const int known = m->selection < 4, to[4] = { MID0, MID1, known ? (m->selection & 1 ? LBAND : LFOLD) : LEFT, known ? (m->selection & 2 ? RBAND : RFOLD) : RIGHT };
    for (int i = 0; i < 4; i++) {
        int64_t age, t = rec_time(m->t_ms, &age);
        const int good = isfinite(m->db[i]) && fabsf(m->db[i]) < 1000;
        A[to[i]].seen = 1; A[to[i]].ok = good; A[to[i]].v = m->db[i]; A[to[i]].at = m->t_ms;
        if (good) rec("%lld,metric,%s,%.2f,dB,ok,%s,%lld\n", (long long)t, ANT[to[i]], (double)m->db[i], S.mod, (long long)age);
        else rec("%lld,metric,%s,,dB,read_error,%s,%lld\n", (long long)t, ANT[to[i]], S.mod, (long long)age);
    }
}

static int sock_open(const char *dir, const char *name) {
    struct sockaddr_un a = { .sun_family = AF_UNIX };
    if ((size_t)snprintf(a.sun_path, sizeof a.sun_path, "%s/%s", dir, name) >= sizeof a.sun_path) return -1;
    unlink(a.sun_path);
    int s = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (s >= 0 && bind(s, (struct sockaddr *)&a, sizeof a) < 0) { fprintf(stderr, "%s: %s\n", a.sun_path, strerror(errno)); close(s); s = -1; }
    return s;
}

static void sock_close(int *s, const char *dir, const char *name) {
    char p[400];
    if (*s < 0) return;
    snprintf(p, sizeof p, "%s/%s", dir, name);
    unlink(p); close(*s); *s = -1;
}

static void strength_drain(void) {
    bh_strength m;
    for (int i = 0; i < 64; i++) {
        ssize_t n = recv(S.sock, &m, sizeof m, MSG_DONTWAIT | MSG_TRUNC);
        if (n < 0) return;
        m.mod[sizeof m.mod - 1] = 0;
        if (n == (ssize_t)sizeof m) strength(&m, boot_ms());
    }
}

/* ---- from the mod that has the radio: looks ---- */

typedef struct { bh_look m; int fd; } look;
static struct {
    const char *card; int any_card;         /* any_card: tests, a folder that is no card */
    int want, sock, any; uint32_t seq; long lost; int number;          /* main thread only */
    pthread_mutex_t mu; pthread_cond_t cv;
    look q[LOOK_SLOTS]; unsigned in, out;
    long bytes, saved, saved_told, failed; int end, ended; int64_t saved_at;
    char bad[64];                           /* why the writer stopped; the main thread takes it */
} K = { .sock = -1, .mu = PTHREAD_MUTEX_INITIALIZER, .cv = PTHREAD_COND_INITIALIZER };

static int card_ready(long more) {               /* a card is a file system of its own at its place; a computer on USB takes it away */
    struct stat a, b;
    struct statvfs v;
    char up[400];
    snprintf(up, sizeof up, "%s/..", K.card);
    if (stat(K.card, &a) < 0 || stat(up, &b) < 0 || (!K.any_card && a.st_dev == b.st_dev)) return 0;
    return statvfs(K.card, &v) == 0 && !(v.f_flag & ST_RDONLY) && (unsigned long long)v.f_bavail * v.f_frsize >= BH_CARD_FREE + (unsigned long long)more;
}

static int look_save(const look *l, int nr) {
    static char b[1 << 20];
    static const char *const side[] = { "\"left_fold\",\"right_fold\"", "\"left_head\",\"right_fold\"", "\"left_fold\",\"right_head\"", "\"left_head\",\"right_head\"" };
    char d[300], p[400], q[400], gain[40] = "";
    if (!card_ready((long)l->m.bytes)) { errno = ENOSPC; return -1; }       /* gone, or down to what DJI's recordings keep */
    snprintf(d, sizeof d, "%s/BlackHole", K.card); mkdir(d, 0755);
    snprintf(d, sizeof d, "%s/BlackHole/%s", K.card, g_session); mkdir(d, 0755);
    snprintf(p, sizeof p, "%s/look_%06d.iqp", d, nr);
    int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644), bad = fd < 0;
    for (off_t at = 0; !bad && at < (off_t)l->m.bytes; ) {
        size_t n = (size_t)((off_t)l->m.bytes - at) < sizeof b ? (size_t)((off_t)l->m.bytes - at) : sizeof b;
        ssize_t r = pread(l->fd, b, n, at);                 /* read, not mapped: the sender could shorten it */
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) { if (!r) errno = EPROTO; bad = 1; }
        else if (put_all(fd, b, (size_t)r) < 0) bad = 1;
        else at += r;
    }
    if (!bad && fdatasync(fd) < 0) bad = 1;
    int e = errno;
    if (fd >= 0) { posix_fadvise(fd, 0, 0, POSIX_FADV_DONTNEED); if (close(fd) < 0 && !bad) { bad = 1; e = errno; } }
    if (bad) { if (fd >= 0) unlink(p); errno = e; return -1; }
    /* the .json comes last: it says that the .iqp is whole */
    if (l->m.gain_db != BH_NO_GAIN) snprintf(gain, sizeof gain, ",\"gain_db\":%d", l->m.gain_db);
    int n = snprintf(b, sizeof b, "{\"sample_rate\":%u,\"centre_hz\":%llu,\"antennas\":[\"mid_1\",\"mid_2\",%s]%s,\"t_ms\":%lld,\"session\":\"%s\",\"source\":\"%s\"}\n",
                     l->m.sample_rate, (unsigned long long)l->m.centre_hz, side[l->m.selection], gain, (long long)l->m.t_ms, g_session, l->m.mod);
    snprintf(p, sizeof p, "%s/.look.new", d); snprintf(q, sizeof q, "%s/look_%06d.json", d, nr);
    fd = open(p, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    bad = fd < 0 || put_all(fd, b, (size_t)n) < 0;
    e = errno;
    if (fd >= 0) close(fd);
    if (!bad && rename(p, q) < 0) { bad = 1; e = errno; }
    if (bad) unlink(p);
    errno = e;
    return bad ? -1 : 0;
}

static void *look_writer(void *arg) {
    (void)arg;
    int nr = 1;
    pthread_mutex_lock(&K.mu);
    for (;;) {
        while (K.out == K.in && !K.end) pthread_cond_wait(&K.cv, &K.mu);
        if (K.out == K.in) break;
        look l = K.q[K.out % LOOK_SLOTS];
        int skip = K.bad[0];
        pthread_mutex_unlock(&K.mu);
        while (__atomic_load_n(&g_hold, __ATOMIC_RELAXED)) usleep(5000);
        int bad = skip ? 0 : look_save(&l, nr), e = errno;
        close(l.fd);
        pthread_mutex_lock(&K.mu);
        K.out++; K.bytes -= (long)l.m.bytes;
        K.failed += bad || skip;            /* handed over, but not on the card */
        if (bad) {
            fprintf(stderr, "looks stop: %s\n", strerror(e));
            snprintf(K.bad, sizeof K.bad, "%s", e == ENOSPC ? "card_full_or_gone" : e == EPROTO ? "bad_look" : "card_error");
        } else if (!skip) { nr++; K.saved++; K.saved_at = l.m.t_ms; }
    }
    K.ended = 1;
    pthread_cond_broadcast(&K.cv);
    pthread_mutex_unlock(&K.mu);
    return NULL;
}

static void looks_lost(int64_t t) {
    char v[40];
    if (!K.lost) return;
    snprintf(v, sizeof v, "looks_lost_%ld", K.lost);
    rec_event(t, "gap", v, "recorder");
    K.lost = 0;
}

static void looks_drain(void) {
    for (int i = 0; i < 64; i++) {
        look l = { .fd = -1 };
        union { struct cmsghdr h; char b[CMSG_SPACE(sizeof(int) * 4)]; } c;
        struct iovec v = { &l.m, sizeof l.m };
        struct msghdr h = { .msg_iov = &v, .msg_iovlen = 1, .msg_control = c.b, .msg_controllen = sizeof c.b };
        struct stat st;
        ssize_t n = recvmsg(K.sock, &h, MSG_DONTWAIT | MSG_CMSG_CLOEXEC);
        if (n < 0) return;
        for (struct cmsghdr *k = CMSG_FIRSTHDR(&h); k; k = CMSG_NXTHDR(&h, k))
            if (k->cmsg_level == SOL_SOCKET && k->cmsg_type == SCM_RIGHTS)
                for (size_t j = 0; j < (k->cmsg_len - CMSG_LEN(0)) / sizeof(int); j++) {
                    int fd;
                    memcpy(&fd, CMSG_DATA(k) + j * sizeof fd, sizeof fd);
                    if (l.fd >= 0) close(fd); else l.fd = fd;
                }
        l.m.mod[sizeof l.m.mod - 1] = 0;
        const int64_t now = boot_ms();
        /* a memory file only: reading from anything else could hang */
        int ok = n == (ssize_t)sizeof l.m && l.fd >= 0 && l.m.magic == BH_MAGIC_LOOK && id_ok(l.m.mod) && l.m.selection < 4 && l.m.bytes > 0 && l.m.bytes <= LOOK_MAX &&
                 l.m.t_ms <= now + 50 && l.m.t_ms > now - 10000 && fstat(l.fd, &st) == 0 && S_ISREG(st.st_mode) && st.st_size >= (off_t)l.m.bytes;
        if (!ok) { if (l.fd >= 0) close(l.fd); continue; }
        if (K.any && l.m.seq > K.seq) K.lost += (long)(l.m.seq - K.seq);
        K.any = 1; K.seq = l.m.seq + 1;
        pthread_mutex_lock(&K.mu);
        ok = K.in - K.out < LOOK_SLOTS && K.bytes + (long)l.m.bytes <= BH_QUEUE;
        if (ok) { K.q[K.in++ % LOOK_SLOTS] = l; K.bytes += (long)l.m.bytes; pthread_cond_broadcast(&K.cv); }
        pthread_mutex_unlock(&K.mu);
        if (!ok) { close(l.fd); K.lost++; }
    }
}

/* once a tick: is the card there, what became of the looks */
static void looks_tick(long tick, int64_t t, const char *shared) {
    char v[64], bad[64];
    pthread_mutex_lock(&K.mu);
    long saved = K.saved;
    K.lost += K.failed; K.failed = 0;
    memcpy(bad, K.bad, sizeof bad);
    if (bad[0] && K.in == K.out) K.bad[0] = 0;              /* the rest of the queue is gone too: may start again */
    pthread_mutex_unlock(&K.mu);
    if (K.sock >= 0 && (bad[0] || !K.want)) {
        sock_close(&K.sock, shared, BH_LOOKS); K.any = 0;
        rec_event(t, "looks_stop", bad[0] ? bad : "switched_off", "recorder");
    } else if (K.sock < 0 && K.want && *shared && !bad[0] && tick % CARD_TICKS == 0 && card_ready(LOOK_MAX) && (K.sock = sock_open(shared, BH_LOOKS)) >= 0)
        rec_event(t, "looks_start", "card_ready", "recorder");
    looks_lost(t);
    if (saved != K.saved_told && (tick % SYNC_TICKS == 0 || !*shared)) {
        K.saved_told = saved;
        snprintf(v, sizeof v, "look_%06ld", saved);
        rec_event(t, "looks_saved", v, "recorder");         /* the newest one that is whole on the card */
    }
}

/* ---- DJI's log ---- */

static void got(int i, int v, int64_t t) {
    /* DJI writes 0 for a group without a reading (seen in real logs) */
    M[i].status = i >= E3T && v == 0 ? NO_READING : OK;
    M[i].value = v;
    M[i].at = t;
    int64_t age;
    t = rec_time(t, &age);
    if (M[i].status != OK) rec("%lld,metric,%s,,%s,read_error,dji_system_log,0\n", (long long)t, M[i].name, M[i].unit);
    else if (M[i].tenths) rec("%lld,metric,%s,%.1f,%s,ok,dji_system_log,0\n", (long long)t, M[i].name, v / 10.0, M[i].unit);
    else rec("%lld,metric,%s,%d,%s,ok,dji_system_log,0\n", (long long)t, M[i].name, v, M[i].unit);
}

static int num(const char *s, const char *key, int *v) {
    const char *q = strstr(s, key);
    return q && sscanf(q + strlen(key), "%d", v) == 1;
}

static void line(const char *s, int64_t t) {
    int a, b, c, d;
    const char *q;
    if (s[0] < '0' || s[0] > '9' || s[2] != '-') return;        /* every line starts with its date */
    if ((q = strstr(s, "real_soc:"))) {
        if (num(q, "real_soc:", &a) && num(q, ",bat_on_charge:", &b) && num(q, ",current:", &c) && num(q, ",temperature:", &d)) {
            got(CHARGE, a, t); got(CHARGING, b, t); got(CURRENT, c, t); got(BTEMP, d, t);
        }
    } else if ((q = strstr(s, "fan capture cnt["))) {
        if (num(q, "duty[", &a) && num(q, "target[", &b) && num(q, "rpm[", &c)) { got(DUTY, a, t); got(TARGET, b, t); got(RPM, c, t); }
    } else if ((q = strstr(s, "get battery dynamic info: "))) {
        if (num(q, "voltage[", &a)) got(VOLT, a, t);
    } else if ((q = strstr(s, "_temperature_group, "))) {
        static const char *const g[] = { " e3t", " s2", " rf", " panel" };
        int v;
        if (sscanf(q, "_temperature_group, %*d<-> %d", &v) != 1) return;
        for (int i = 0; i < 4; i++) {
            size_t k = strlen(g[i]);
            if (q - s >= (long)k && !strncmp(q - k, g[i], k)) got(E3T + i, v, t);
        }
    }
}

static struct { const char *path; int fd; dev_t dev; ino_t ino; off_t pos; char l[LINE_MAX_]; size_t n; int skip; } L = { .fd = -1 };

static void log_open(int at_end) {
    struct stat st;
    L.fd = open(L.path, O_RDONLY | O_CLOEXEC);
    if (L.fd < 0) return;
    if (fstat(L.fd, &st) < 0) { close(L.fd); L.fd = -1; return; }
    L.dev = st.st_dev; L.ino = st.st_ino; L.n = 0;
    L.pos = at_end ? st.st_size : 0;
    L.skip = at_end && st.st_size > 0;      /* the line we may have landed in */
}

static void log_drain(int64_t t) {
    static char b[32 * 1024];
    struct stat st;
    if (fstat(L.fd, &st) == 0) {
        if (st.st_size < L.pos) { L.pos = 0; L.n = 0; L.skip = 0; }                     /* emptied in place */
        if (st.st_size - L.pos > READ_MAX) {
            L.pos = st.st_size - READ_MAX; L.n = 0; L.skip = 1;
            rec_event(t, "gap", "log_too_fast", "recorder");
        }
    }
    ssize_t r;
    for (long all = 0; all < 2 * READ_MAX && (r = pread(L.fd, b, sizeof b, L.pos)) > 0; all += r) {
        L.pos += r;
        for (ssize_t i = 0; i < r; i++) {
            if (b[i] == '\n') {
                L.l[L.n] = 0;
                if (!L.skip) line(L.l, t);
                L.n = 0; L.skip = 0;
            } else if (L.n < sizeof L.l - 1) L.l[L.n++] = b[i] ? b[i] : ' ';
            else L.skip = 1;                /* too long to be one of ours */
        }
    }
}

static void log_poll(int64_t t) {
    struct stat st;
    if (L.fd < 0) { log_open(0); if (L.fd < 0) return; }
    log_drain(t);
    if (stat(L.path, &st) == 0 && (st.st_ino != L.ino || st.st_dev != L.dev)) {         /* DJI began a new file */
        log_drain(t);                       /* what came between the two looks */
        close(L.fd);
        log_open(0);
        if (L.fd >= 0) log_drain(t);
    }
}

/* ---- the latest values ---- */

static char g_live[300], g_tmp[310];

/* Only in RAM: once a second would wear the flash. */
static int live_init(const char *dir, int any) {
    struct statfs f;
    if (mkdir(dir, 0755) < 0 && errno != EEXIST) return -1;
    if (statfs(dir, &f) < 0) return -1;
    if (!any && (unsigned long)f.f_type != 0x01021994UL && (unsigned long)f.f_type != 0x858458f6UL) return -1;   /* tmpfs, ramfs */
    snprintf(g_live, sizeof g_live, "%s/latest.csv", dir);
    snprintf(g_tmp, sizeof g_tmp, "%s/.latest.new", dir);
    return 0;
}

static int ant_on(int i) {
    if (S.sel > 3 || S.sel < 0) return i == MID0 || i == MID1 || i == LEFT || i == RIGHT;
    return i == MID0 || i == MID1 || i == (S.sel & 1 ? LBAND : LFOLD) || i == (S.sel & 2 ? RBAND : RFOLD);
}

static void live_write(int64_t t) {
    static char b[4096];
    if (!*g_live) return;
    int n = meta(b, sizeof b, t);
    n += snprintf(b + n, sizeof b - (size_t)n, "%lld,meta,running,%s,,ok,mod_status,\n", (long long)t, R.mod ? bh_mod_name(R.mod) : "unknown");
    for (int i = 0; i < N; i++) {
        char v[24] = "", age[24] = "";
        const char *st = "read_error";
        if (M[i].status != NONE) snprintf(age, sizeof age, "%lld", (long long)(t - M[i].at));
        if (M[i].status == OK) {
            if (M[i].tenths) snprintf(v, sizeof v, "%.1f", M[i].value / 10.0);
            else snprintf(v, sizeof v, "%d", M[i].value);
            st = t - M[i].at > M[i].stale_ms ? "stale" : "ok";
        }
        n += snprintf(b + n, sizeof b - (size_t)n, "%lld,metric,%s,%s,%s,%s,dji_system_log,%s\n", (long long)t, M[i].name, v, M[i].unit, st, age);
    }
    if (S.any) n += snprintf(b + n, sizeof b - (size_t)n, "%lld,meta,rx_selection,%s,,ok,%s,\n", (long long)t, sel_name(S.sel), S.mod);
    for (int i = 0; i < NA; i++) {          /* an antenna that is not switched on now keeps its last value, as stale */
        if (!A[i].seen) continue;
        const long long age = t - A[i].at;
        if (A[i].ok) n += snprintf(b + n, sizeof b - (size_t)n, "%lld,metric,%s,%.2f,dB,%s,%s,%lld\n", (long long)t, ANT[i], (double)A[i].v, age > STRENGTH_STALE_MS || !ant_on(i) ? "stale" : "ok", S.mod, age);
        else n += snprintf(b + n, sizeof b - (size_t)n, "%lld,metric,%s,,dB,read_error,%s,%lld\n", (long long)t, ANT[i], S.mod, age);
    }
    unlink(g_tmp);
    int fd = open(g_tmp, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0644);
    if (fd < 0) return;
    int ok = write(fd, b, (size_t)n) == n;
    close(fd);
    if (ok) rename(g_tmp, g_live);
    else unlink(g_tmp);
}

static int writer_wait(pthread_mutex_t *mu, pthread_cond_t *cv, int *end, const int *ended) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_sec += END_WAIT_S;
    pthread_mutex_lock(mu);
    *end = 1;
    pthread_cond_broadcast(cv);
    int r = 0;
    while (!*ended && r == 0) r = pthread_cond_timedwait(cv, mu, &ts);
    r = *ended;
    pthread_mutex_unlock(mu);
    return r;
}

static void on_hold(int s) { __atomic_store_n(&g_hold, s == SIGUSR1, __ATOMIC_RELAXED); }

int main(int argc, char **argv) {
    if (argc != 2 && argc != 5) { fprintf(stderr, "usage: recorder DATA_DIR [LOG SHARED_DIR CARD_DIR]\n"); return 2; }
    const int test = argc == 5;
    const char *shared = test ? argv[3] : BH_SHARED;
    R.dir = argv[1];
    L.path = test ? argv[2] : "/blackbox/system/system.log";
    K.card = test ? argv[4] : "/mnt/media_rw/sdcard0"; K.any_card = test;
    struct sched_param sp = { 0 };
    sched_setscheduler(0, SCHED_OTHER, &sp);            /* never in the way of the picture */
    setpriority(PRIO_PROCESS, 0, 15);
    signal(SIGPIPE, SIG_IGN);
    struct sigaction sa = { .sa_handler = on_stop };
    sigaction(SIGTERM, &sa, NULL); sigaction(SIGINT, &sa, NULL); sigaction(SIGHUP, &sa, NULL);

    if (test) { signal(SIGUSR1, on_hold); signal(SIGUSR2, on_hold); }

    firmware_read();
    session_make();
    char p[400];
    mkdir(R.dir, 0755);
    snprintf(p, sizeof p, "%s/recorder.lock", R.dir);
    int lock = open(p, O_RDWR | O_CREAT | O_CLOEXEC, 0644), held = -1;
    for (int i = 0; lock >= 0 && i < 20 && (held = flock(lock, LOCK_EX | LOCK_NB)) < 0; i++) usleep(100000);  /* an earlier one may be closing */
    if (held < 0) { fprintf(stderr, "another recorder runs\n"); return 1; }

    if (live_init(shared, test) < 0) { fprintf(stderr, "no latest values: the folder is not in RAM\n"); shared = ""; }
    if (*shared) { char q[400]; snprintf(q, sizeof q, "%s/%s", shared, BH_LOOKS); unlink(q); S.sock = sock_open(shared, BH_IN); }      /* one left by a killed recorder */
    log_open(1);
    if (L.fd < 0) fprintf(stderr, "%s: %s\n", L.path, strerror(errno));

    /* what has the radio comes first, so that the recording begins with it */
    pthread_t th;
    if (pthread_create(&th, NULL, rec_writer, NULL) != 0 || pthread_detach(th) != 0 || pthread_create(&th, NULL, look_writer, NULL) != 0 || pthread_detach(th) != 0) { fprintf(stderr, "no threads\n"); return 1; }
    int64_t t = boot_ms(), next = t;
    int opened = 0, eof = 0;
    for (long tick = 0; !g_stop && !eof; ) {
        int64_t wait = next - boot_ms();
        struct pollfd in[3] = { { .fd = 0, .events = POLLIN }, { .fd = S.sock, .events = POLLIN }, { .fd = K.sock, .events = POLLIN } };   /* -1 is passed over */
        int woke = poll(in, 3, wait > 0 ? (int)wait : 0);
        if (woke > 0 && in[1].revents) strength_drain();
        if (woke > 0 && in[2].revents) looks_drain();
        if (woke > 0 && in[0].revents && wait > 0) {
            char c;
            ssize_t r = read(0, &c, 1);
            if (r == 0 || (r < 0 && errno != EINTR && errno != EAGAIN)) eof = 1;
            else if (r == 1 && (c == BH_LOOKS_ON || c == BH_LOOKS_OFF)) K.want = c == BH_LOOKS_ON;
            else if (r == 1 && bh_mod_name(c) && c != R.mod) {
                t = boot_ms();
                if (opened && R.mod && R.mod != BH_DJI) rec_event(t, "mod_stop", bh_mod_name(R.mod), "mod_status");
                if (opened && c != BH_DJI) rec_event(t, "mod_start", bh_mod_name(c), "mod_status");
                R.mod = c;
            }
            continue;
        }
        if (wait > 0) continue;
        t = boot_ms();
        next = t - next > BH_TICK_MS ? t + BH_TICK_MS : next + BH_TICK_MS;     /* after a stall: no catching up */
        if (!opened) { if (R.mod || tick) { rec_open(t, "start"); opened = 1; } }
        log_poll(t);
        looks_tick(tick, t, shared);
        live_write(t);
        if (++tick % SYNC_TICKS == 0) {
            block *k = &RQ[R.in % BLOCKS];
            if (k->n) { k->sync = 1; rec_flush(); }
        }
        if (R.on && R.size >= BH_FILE_MAX && rec_free() >= 4 && rec_close(t, "size_limit")) rec_open(t, "continued");
        rec_free();                         /* did the writer give up? */
    }
    t = boot_ms();
    if (L.fd >= 0) log_poll(t);
    if (S.sock >= 0) strength_drain();
    if (K.sock >= 0) looks_drain();
    sock_close(&S.sock, shared, BH_IN); sock_close(&K.sock, shared, BH_LOOKS);
    if (!writer_wait(&K.mu, &K.cv, &K.end, &K.ended)) fprintf(stderr, "the SD card does not answer; the last looks are missing\n");
    if (K.want || K.saved) { K.want = 0; looks_tick(1, t, ""); }
    for (int i = 0; i < 100 * END_WAIT_S && !rec_close(boot_ms(), g_stop ? "signal" : "switched_off"); i++) usleep(10000);
    if (!writer_wait(&R.mu, &R.cv, &R.end, &R.ended)) fprintf(stderr, "the recording's disk does not answer; its end is missing\n");
    if (*g_live) unlink(g_live);
    fflush(NULL);
    _exit(0);                               /* a writer may still hang on a dead card */
}
