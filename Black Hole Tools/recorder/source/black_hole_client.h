/*
 * black_hole_client.h: how a mod that has the radio hands readings to the Black Hole Recorder. Copy this file into your mod.
 *
 *   static bh_client bh = BH_CLIENT("analog");            your mod's id, a-z 0-9 _
 *   bh_send_strength(&bh, BH_LEFT_FOLD_RIGHT_FOLD, gain_db, db);          about 20 times a second, four values
 *
 * and, only if you can spare the time and the memory for a short look at the raw signal of all four antennas:
 *   if (bh_wants_looks()) {
 *       void *p = bh_look_begin(&bh, bytes);              memory of its own; fill it with .iqp frames (format 4)
 *       ...
 *       bh_look_send(&bh, selection, gain_db, centre_hz, sample_rate, t_ms);        or bh_look_drop(&bh)
 *   }
 *
 * No call waits for the recorder or for the SD card. Without a recorder a call does nothing and returns -1. What the
 * recorder missed it sees by the numbers. Use one client from one thread.
 *
 * Order of the four values: middle 0, middle 1, left, right (receivers 0 to 3). NAN: no reading. Strength in dB with your
 * own zero. The selection must be what the switches really were, or BH_SELECTION_UNKNOWN. bh_now_ms() is the time to use.
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef BLACK_HOLE_CLIENT_H
#define BLACK_HOLE_CLIENT_H
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#ifndef BH_SHARED
#define BH_SHARED "/tmp/black-hole"
#endif
#define BH_IN "in.sock"                     /* strength */
#define BH_LOOKS "looks.sock"               /* there only while looks are wanted and the card is ready */
#define BH_MAGIC_STRENGTH 0x31534842u       /* "BHS1" */
#define BH_MAGIC_LOOK     0x314c4842u       /* "BHL1" */
#define BH_NO_GAIN (-32768)

enum {                                      /* bit 0: left headband, bit 1: right headband */
    BH_LEFT_FOLD_RIGHT_FOLD = 0, BH_LEFT_BAND_RIGHT_FOLD = 1, BH_LEFT_FOLD_RIGHT_BAND = 2, BH_LEFT_BAND_RIGHT_BAND = 3,
    BH_SELECTION_UNKNOWN = 255
};

typedef struct {                            /* 48 bytes, no holes */
    uint32_t magic, seq;
    int64_t t_ms;                           /* CLOCK_BOOTTIME */
    char mod[12];
    int16_t gain_db;
    uint8_t selection, zero;
    float db[4];
} bh_strength;

typedef struct {                            /* 56 bytes, no holes; the samples come as a file descriptor with it */
    uint32_t magic, seq;
    int64_t t_ms;                           /* of the first sample */
    char mod[12];
    int16_t gain_db;
    uint8_t selection, zero;
    uint64_t centre_hz;
    uint32_t sample_rate, bytes;
    uint64_t zero2;
} bh_look;

typedef struct { const char *mod; int sock, fd; uint32_t seq, look_seq, bytes; void *p; } bh_client;
#define BH_CLIENT(id) { id, -1, -1, 0, 0, 0, NULL }

static inline int64_t bh_now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_BOOTTIME, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static inline int bh_send_(bh_client *c, const char *to, const void *m, size_t n, int fd) {
    struct sockaddr_un a;
    struct iovec v = { (void *)(uintptr_t)m, n };
    union { struct cmsghdr h; char b[CMSG_SPACE(sizeof(int))]; } k;
    struct msghdr h;
    if (c->sock < 0) c->sock = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (c->sock < 0) return -1;
    memset(&a, 0, sizeof a); memset(&h, 0, sizeof h); memset(&k, 0, sizeof k);
    a.sun_family = AF_UNIX;
    strncpy(a.sun_path, to, sizeof a.sun_path - 1);
    h.msg_name = &a; h.msg_namelen = sizeof a; h.msg_iov = &v; h.msg_iovlen = 1;
    if (fd >= 0) {
        h.msg_control = k.b; h.msg_controllen = sizeof k.b;
        k.h.cmsg_level = SOL_SOCKET; k.h.cmsg_type = SCM_RIGHTS; k.h.cmsg_len = CMSG_LEN(sizeof(int));
        memcpy(CMSG_DATA(&k.h), &fd, sizeof fd);
    }
    return sendmsg(c->sock, &h, MSG_DONTWAIT | MSG_NOSIGNAL) == (ssize_t)n ? 0 : -1;
}

static inline int bh_send_strength(bh_client *c, int selection, int gain_db, const float db[4]) {
    bh_strength m;
    memset(&m, 0, sizeof m);
    m.magic = BH_MAGIC_STRENGTH; m.seq = c->seq++; m.t_ms = bh_now_ms();
    strncpy(m.mod, c->mod, sizeof m.mod - 1);
    m.gain_db = (int16_t)gain_db; m.selection = (uint8_t)selection;
    memcpy(m.db, db, sizeof m.db);
    return bh_send_(c, BH_SHARED "/" BH_IN, &m, sizeof m, -1);
}

static inline int bh_wants_looks(void) { return access(BH_SHARED "/" BH_LOOKS, F_OK) == 0; }

static inline void bh_look_drop(bh_client *c) {
    if (c->p) munmap(c->p, c->bytes);
    if (c->fd >= 0) close(c->fd);
    c->p = NULL; c->fd = -1;
}

static inline void *bh_look_begin(bh_client *c, uint32_t bytes) {
    bh_look_drop(c);
    c->fd = (int)syscall(SYS_memfd_create, "black-hole-look", 1u /* close on exec */);
    if (c->fd < 0) return NULL;
    c->bytes = bytes;
    void *p = ftruncate(c->fd, (off_t)bytes) == 0 ? mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, c->fd, 0) : MAP_FAILED;
    if (p == MAP_FAILED) { bh_look_drop(c); return NULL; }
    return c->p = p;
}

static inline int bh_look_send(bh_client *c, int selection, int gain_db, uint64_t centre_hz, uint32_t sample_rate, int64_t t_ms) {
    bh_look m;
    if (!c->p) return -1;
    memset(&m, 0, sizeof m);
    m.magic = BH_MAGIC_LOOK; m.seq = c->look_seq++; m.t_ms = t_ms;
    strncpy(m.mod, c->mod, sizeof m.mod - 1);
    m.gain_db = (int16_t)gain_db; m.selection = (uint8_t)selection;
    m.centre_hz = centre_hz; m.sample_rate = sample_rate; m.bytes = c->bytes;
    const int r = bh_send_(c, BH_SHARED "/" BH_LOOKS, &m, sizeof m, c->fd);
    bh_look_drop(c);                        /* the recorder has its own hold on the memory now */
    return r;
}
#endif
