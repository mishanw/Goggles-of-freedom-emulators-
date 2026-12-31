#include "falcon_link.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_MSC_VER)
#define FALCON_THREAD_LOCAL __declspec(thread)
#else
#define FALCON_THREAD_LOCAL _Thread_local
#endif

/* Encoder path uses thread-local RS matrices: zero shared mutable state. */
#define RS_CACHE_CAP 8

typedef struct {
    uint8_t k;
    uint8_t n;
    falcon_rs_t rs;
} rs_cache_entry_t;

static FALCON_THREAD_LOCAL rs_cache_entry_t tls_rs_cache[RS_CACHE_CAP];
static FALCON_THREAD_LOCAL size_t tls_rs_cache_len = 0;
static FALCON_THREAD_LOCAL size_t tls_rs_cache_next = 0;

static const falcon_rs_t *get_rs_tls(uint8_t k, uint8_t n)
{
    for (size_t i = 0; i < tls_rs_cache_len; i++) {
        if (tls_rs_cache[i].k == k && tls_rs_cache[i].n == n) {
            return &tls_rs_cache[i].rs;
        }
    }

    falcon_rs_t tmp;
    if (falcon_rs_init(&tmp, k, n) != 0) {
        return NULL;
    }

    size_t slot;
    if (tls_rs_cache_len < RS_CACHE_CAP) {
        slot = tls_rs_cache_len++;
    } else {
        slot = tls_rs_cache_next;
        tls_rs_cache_next = (tls_rs_cache_next + 1u) % RS_CACHE_CAP;
    }
    tls_rs_cache[slot].k = k;
    tls_rs_cache[slot].n = n;
    tls_rs_cache[slot].rs = tmp;
    return &tls_rs_cache[slot].rs;
}

/* Decoder path caches RS matrices inside the decoder context instance. */
static const falcon_rs_t *get_rs_ctx(falcon_rx_ctx_t *ctx, uint8_t k, uint8_t n)
{
    if (!ctx) {
        return NULL;
    }
    size_t used = 0;
    for (size_t i = 0; i < FALCON_RS_CACHE_SLOTS; i++) {
        const falcon_rs_cache_slot_t *slot = &ctx->rs_cache[i];
        if (!slot->valid) {
            continue;
        }
        used++;
        if (slot->k == k && slot->n == n) {
            return &slot->rs;
        }
    }

    falcon_rs_t tmp;
    if (falcon_rs_init(&tmp, k, n) != 0) {
        return NULL;
    }

    size_t pick = FALCON_RS_CACHE_SLOTS;
    for (size_t i = 0; i < FALCON_RS_CACHE_SLOTS; i++) {
        if (!ctx->rs_cache[i].valid) {
            pick = i;
            break;
        }
    }
    if (pick == FALCON_RS_CACHE_SLOTS) {
        pick = ctx->rs_cache_next % FALCON_RS_CACHE_SLOTS;
        ctx->rs_cache_next = (uint32_t)((pick + 1u) % FALCON_RS_CACHE_SLOTS);
    }
    (void)used;
    ctx->rs_cache[pick].valid = 1u;
    ctx->rs_cache[pick].k = k;
    ctx->rs_cache[pick].n = n;
    ctx->rs_cache[pick].rs = tmp;
    return &ctx->rs_cache[pick].rs;
}

static inline void put_be16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)((v >> 8) & 0xFFu);
    p[1] = (uint8_t)(v & 0xFFu);
}

static inline uint16_t get_be16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static inline void put_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)((v >> 24) & 0xFFu);
    p[1] = (uint8_t)((v >> 16) & 0xFFu);
    p[2] = (uint8_t)((v >> 8) & 0xFFu);
    p[3] = (uint8_t)(v & 0xFFu);
}

static inline uint32_t get_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) |
           ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) |
           (uint32_t)p[3];
}

static void write_subblock_hdr_crc(uint8_t *sb,
                                   uint8_t ver_flags,
                                   uint8_t stream_id,
                                   uint32_t block_id,
                                   uint8_t sub_idx,
                                   uint8_t fec_k,
                                   uint8_t fec_n,
                                   uint8_t valid_len)
{
    put_be16(sb + 0, FALCON_MAGIC);
    sb[2] = ver_flags;
    sb[3] = stream_id;
    put_be32(sb + 4, block_id);
    sb[8] = sub_idx;
    sb[9] = fec_k;
    sb[10] = fec_n;
    sb[11] = valid_len;

    uint16_t crc = falcon_crc16_ccitt(sb, FALCON_HDR_SIZE + FALCON_PAYLOAD_SIZE);
    put_be16(sb + FALCON_HDR_SIZE + FALCON_PAYLOAD_SIZE, crc);
}

int falcon_block_encode(uint32_t block_id,
                        uint8_t stream_id,
                        uint8_t flags,
                        uint8_t fec_k,
                        uint8_t fec_n,
                        int keep_fixed_k,
                        const uint8_t *payload,
                        size_t payload_len,
                        uint8_t *out_subblocks,
                        size_t max_subblocks)
{
    if (!out_subblocks || fec_k == 0 || fec_n < fec_k ||
        fec_k > FALCON_FEC_MAX_K || fec_n > FALCON_FEC_MAX_N) {
        return -1;
    }
    if (payload_len > 0 && !payload) {
        return -1;
    }
    if (payload_len > (size_t)fec_k * FALCON_PAYLOAD_SIZE) {
        return -1;
    }
    /* Fixed k fills k-1 full shards before the last one: a shorter payload would leave an
     * empty shard after a partial one and the receiver could not recover the exact length. */
    if (keep_fixed_k && payload_len < (size_t)(fec_k - 1u) * FALCON_PAYLOAD_SIZE) {
        return -1;
    }

    uint8_t eff_k = fec_k;
    uint8_t parity_cnt = (uint8_t)(fec_n - fec_k);
    if (!keep_fixed_k) {
        size_t min_k = (payload_len + FALCON_PAYLOAD_SIZE - 1u) / FALCON_PAYLOAD_SIZE;
        if (min_k == 0) {
            min_k = 1;
        }
        if (min_k < eff_k) {
            eff_k = (uint8_t)min_k;
        }
    }
    uint8_t eff_n = (uint8_t)(eff_k + parity_cnt);
    if (eff_n > FALCON_FEC_MAX_N || (size_t)eff_n > max_subblocks) {
        return -1;
    }

    const falcon_rs_t *rs = get_rs_tls(eff_k, eff_n);
    if (!rs) {
        return -1;
    }

    uint8_t ver_flags = (uint8_t)((FALCON_PROTO_VER << 4) | (flags & 0x0Fu));
    const uint8_t *data_ptrs[FALCON_FEC_MAX_K];
    uint8_t *parity_ptrs[FALCON_FEC_MAX_N];

    size_t rem = payload_len;
    size_t off = 0;
    uint8_t last_valid_len = 0;

    for (uint8_t i = 0; i < eff_k; i++) {
        uint8_t *sb = out_subblocks + (size_t)i * FALCON_SUBBLOCK_SIZE;
        uint8_t *pay = sb + FALCON_HDR_SIZE;
        size_t take = rem > FALCON_PAYLOAD_SIZE ? FALCON_PAYLOAD_SIZE : rem;
        if (take > 0) {
            memcpy(pay, payload + off, take);
        }
        if (take < FALCON_PAYLOAD_SIZE) {
            memset(pay + take, 0, FALCON_PAYLOAD_SIZE - take);
        }
        off += take;
        rem -= take;
        if (i == eff_k - 1u) {
            last_valid_len = (uint8_t)take;
        }
        data_ptrs[i] = pay;
        write_subblock_hdr_crc(sb, ver_flags, stream_id, block_id,
                               i, eff_k, eff_n, (uint8_t)take);
    }

    for (uint8_t p = 0; p < parity_cnt; p++) {
        uint8_t *sb = out_subblocks + (size_t)(eff_k + p) * FALCON_SUBBLOCK_SIZE;
        parity_ptrs[p] = sb + FALCON_HDR_SIZE;
    }

    if (parity_cnt > 0) {
        if (falcon_rs_encode(rs, data_ptrs, parity_ptrs, FALCON_PAYLOAD_SIZE) != 0) {
            return -1;
        }
        for (uint8_t p = 0; p < parity_cnt; p++) {
            uint8_t idx = (uint8_t)(eff_k + p);
            uint8_t *sb = out_subblocks + (size_t)idx * FALCON_SUBBLOCK_SIZE;
            /* Parity carries last_valid_len so exact slice length survives loss of shard k-1 */
            write_subblock_hdr_crc(sb, ver_flags, stream_id, block_id,
                                   idx, eff_k, eff_n, last_valid_len);
        }
    }

    return (int)eff_n;
}

int falcon_sbi_validate_subblock(const uint8_t *subblock,
                                 falcon_sbi_hdr_t *hdr,
                                 const uint8_t **payload_out)
{
    if (!subblock || !hdr) {
        return -1;
    }

    uint16_t magic = get_be16(subblock + 0);
    if (magic != FALCON_MAGIC) {
        return -1;
    }

    uint8_t ver_flags = subblock[2];
    if ((uint8_t)(ver_flags >> 4) != FALCON_PROTO_VER) {
        return -1;
    }

    uint8_t fec_k = subblock[9];
    uint8_t fec_n = subblock[10];
    uint8_t sub_idx = subblock[8];
    uint8_t valid_len = subblock[11];

    if (fec_k == 0 || fec_n < fec_k ||
        fec_k > FALCON_FEC_MAX_K || fec_n > FALCON_FEC_MAX_N ||
        sub_idx >= fec_n || valid_len > FALCON_PAYLOAD_SIZE) {
        return -1;
    }

    uint16_t expected_crc = get_be16(subblock + FALCON_HDR_SIZE + FALCON_PAYLOAD_SIZE);
    uint16_t actual_crc = falcon_crc16_ccitt(subblock, FALCON_HDR_SIZE + FALCON_PAYLOAD_SIZE);
    if (expected_crc != actual_crc) {
        return -1;
    }

    hdr->magic = magic;
    hdr->ver_flags = ver_flags;
    hdr->stream_id = subblock[3];
    hdr->block_id = get_be32(subblock + 4);
    hdr->sub_idx = sub_idx;
    hdr->fec_k = fec_k;
    hdr->fec_n = fec_n;
    hdr->valid_len = valid_len;

    if (payload_out) {
        *payload_out = subblock + FALCON_HDR_SIZE;
    }
    return 0;
}

size_t falcon_sbi_parse_packet(const uint8_t *pkt,
                               size_t pkt_len,
                               falcon_sbi_subblock_cb cb,
                               void *user)
{
    if (!pkt || pkt_len < FALCON_SUBBLOCK_SIZE) {
        return 0;
    }

    size_t valid_cnt = 0;
    for (size_t off = 0; off + FALCON_SUBBLOCK_SIZE <= pkt_len; off += FALCON_SUBBLOCK_SIZE) {
        falcon_sbi_hdr_t hdr;
        const uint8_t *pay = NULL;
        if (falcon_sbi_validate_subblock(pkt + off, &hdr, &pay) == 0) {
            valid_cnt++;
            if (cb) {
                cb(&hdr, pay, user);
            }
        }
    }
    return valid_cnt;
}

void falcon_rx_init(falcon_rx_ctx_t *ctx, falcon_block_cb cb, void *user)
{
    if (!ctx) {
        return;
    }
    memset(ctx, 0, sizeof(*ctx));
    ctx->on_block = cb;
    ctx->user = user;
}

static falcon_rx_slot_t *find_or_alloc_slot(falcon_rx_ctx_t *ctx,
                                            const falcon_sbi_hdr_t *hdr)
{
    falcon_rx_slot_t *empty_slot = NULL;
    falcon_rx_slot_t *oldest_unemitted = NULL;
    falcon_rx_slot_t *oldest_emitted = NULL;

    for (size_t i = 0; i < FALCON_RX_SLOTS; i++) {
        falcon_rx_slot_t *s = &ctx->slots[i];
        if (!s->active) {
            if (!empty_slot) {
                empty_slot = s;
            }
            continue;
        }
        if (s->block_id == hdr->block_id && s->stream_id == hdr->stream_id) {
            return s;
        }
        if (s->emitted) {
            if (!oldest_emitted || (int32_t)(s->block_id - oldest_emitted->block_id) < 0) {
                oldest_emitted = s;
            }
        } else {
            if (!oldest_unemitted || (int32_t)(s->block_id - oldest_unemitted->block_id) < 0) {
                oldest_unemitted = s;
            }
        }
    }

    falcon_rx_slot_t *pick = empty_slot;
    if (!pick) {
        pick = oldest_emitted;
    }
    if (!pick) {
        pick = oldest_unemitted;
        if (pick && pick->active && !pick->emitted) {
            ctx->blocks_dropped++;
        }
    }

    memset(pick, 0, sizeof(*pick));
    pick->active = 1;
    pick->block_id = hdr->block_id;
    pick->stream_id = hdr->stream_id;
    pick->flags = (uint8_t)(hdr->ver_flags & 0x0Fu);
    pick->fec_k = hdr->fec_k;
    pick->fec_n = hdr->fec_n;
    return pick;
}

void falcon_rx_feed_subblock(falcon_rx_ctx_t *ctx,
                             const falcon_sbi_hdr_t *hdr,
                             const uint8_t *payload)
{
    if (!ctx || !hdr || !payload) {
        return;
    }
    if (hdr->fec_k == 0 || hdr->fec_n < hdr->fec_k ||
        hdr->fec_k > FALCON_FEC_MAX_K || hdr->fec_n > FALCON_FEC_MAX_N ||
        hdr->sub_idx >= hdr->fec_n) {
        return;
    }

    ctx->subblocks_valid++;

    /* Reject stale shards for very old blocks already behind the ring */
    if (ctx->has_emitted &&
        (int32_t)(ctx->last_emitted_block_id - hdr->block_id) > (int32_t)FALCON_RX_SLOTS) {
        return;
    }

    falcon_rx_slot_t *slot = find_or_alloc_slot(ctx, hdr);
    if (slot->emitted) {
        ctx->subblocks_dup++;
        return;
    }

    /* Consistent block parameters guard against a stray mismatch */
    if (slot->fec_k != hdr->fec_k || slot->fec_n != hdr->fec_n) {
        return;
    }

    uint64_t bit = 1ULL << hdr->sub_idx;
    if (slot->shard_mask & bit) {
        ctx->subblocks_dup++;
        return;
    }

    uint8_t pos = slot->received_count;
    if (pos >= slot->fec_k) {
        return;
    }

    slot->shard_mask |= bit;
    slot->rx_indices[pos] = hdr->sub_idx;
    memcpy(slot->shards[pos], payload, FALCON_PAYLOAD_SIZE);
    slot->received_count++;

    if (hdr->sub_idx == (uint8_t)(slot->fec_k - 1u) || hdr->sub_idx >= slot->fec_k) {
        slot->last_valid_len = hdr->valid_len;
        slot->have_last_len = 1u;
    }

    if (slot->received_count < slot->fec_k) {
        return;
    }

    const falcon_rs_t *rs = get_rs_ctx(ctx, slot->fec_k, slot->fec_n);
    if (!rs) {
        return;
    }

    const uint8_t *rx_ptrs[FALCON_FEC_MAX_K];
    uint8_t *out_ptrs[FALCON_FEC_MAX_K];
    int need_fec = 0;

    for (uint8_t i = 0; i < slot->fec_k; i++) {
        rx_ptrs[i] = slot->shards[i];
        out_ptrs[i] = ctx->out_buf + (size_t)i * FALCON_PAYLOAD_SIZE;
        if (slot->rx_indices[i] >= slot->fec_k) {
            need_fec = 1;
        }
    }

    if (falcon_rs_decode(rs, rx_ptrs, slot->rx_indices, out_ptrs, FALCON_PAYLOAD_SIZE) != 0) {
        return;
    }

    slot->emitted = 1;
    ctx->blocks_completed++;
    if (need_fec) {
        ctx->blocks_fec_recovered++;
    }
    ctx->last_emitted_block_id = slot->block_id;
    ctx->has_emitted = 1;

    size_t total_len = (size_t)(slot->fec_k - 1u) * FALCON_PAYLOAD_SIZE;
    total_len += slot->have_last_len ? (size_t)slot->last_valid_len : FALCON_PAYLOAD_SIZE;

    if (total_len > 0u && ctx->on_block) {
        ctx->on_block(slot->block_id, slot->stream_id, slot->flags,
                      ctx->out_buf, total_len, ctx->user);
    }
}

static void rx_feed_cb(const falcon_sbi_hdr_t *hdr, const uint8_t *payload, void *user)
{
    falcon_rx_feed_subblock((falcon_rx_ctx_t *)user, hdr, payload);
}

size_t falcon_rx_feed_packet(falcon_rx_ctx_t *ctx, const uint8_t *pkt, size_t pkt_len)
{
    if (!ctx || !pkt) {
        return 0;
    }
    return falcon_sbi_parse_packet(pkt, pkt_len, rx_feed_cb, ctx);
}

size_t falcon_rx_feed_raw_payload(falcon_rx_ctx_t *ctx,
                                  const uint8_t *payload,
                                  size_t len)
{
    /* No 802.11 FCS state is consulted: ingest raw SDR payload bytes and let
     * per-256B CRC16 + RS FEC salvage every clean sub-block independently. */
    return falcon_rx_feed_packet(ctx, payload, len);
}

/* ---- .flc binary capture/replay ---- */

struct falcon_flc_writer {
    FILE *fp;
    uint32_t records;
};

static void flc_put_be16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)(v & 0xFFu);
}

static void flc_put_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)((v >> 16) & 0xFFu);
    p[2] = (uint8_t)((v >> 8) & 0xFFu);
    p[3] = (uint8_t)(v & 0xFFu);
}

static uint16_t flc_get_be16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static uint32_t flc_get_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static int flc_write_header(FILE *fp, uint32_t record_count)
{
    uint8_t hdr[16];
    memcpy(hdr, FALCON_FLC_MAGIC_STR, 4);
    flc_put_be16(hdr + 4, (uint16_t)FALCON_FLC_VERSION);
    flc_put_be16(hdr + 6, 0u);
    flc_put_be32(hdr + 8, record_count);
    flc_put_be32(hdr + 12, 0u);
    if (fseek(fp, 0, SEEK_SET) != 0) {
        return -1;
    }
    if (fwrite(hdr, 1, sizeof(hdr), fp) != sizeof(hdr)) {
        return -1;
    }
    return fseek(fp, 0, SEEK_END);
}

falcon_flc_writer_t *falcon_flc_writer_open(const char *path)
{
    if (!path || !path[0]) {
        return NULL;
    }
    FILE *fp = fopen(path, "wb+");
    if (!fp) {
        return NULL;
    }
    if (flc_write_header(fp, 0u) != 0) {
        fclose(fp);
        return NULL;
    }
    falcon_flc_writer_t *w = (falcon_flc_writer_t *)calloc(1, sizeof(*w));
    if (!w) {
        fclose(fp);
        return NULL;
    }
    w->fp = fp;
    return w;
}

int falcon_flc_writer_append(falcon_flc_writer_t *w,
                             const uint8_t *payload,
                             size_t len,
                             uint32_t timestamp_ms)
{
    if (!w || !w->fp || !payload || len == 0 || len > 0x100000u) {
        return -1;
    }
    uint8_t rh[8];
    flc_put_be32(rh + 0, (uint32_t)len);
    flc_put_be32(rh + 4, timestamp_ms);
    if (fwrite(rh, 1, sizeof(rh), w->fp) != sizeof(rh)) {
        return -1;
    }
    if (fwrite(payload, 1, len, w->fp) != len) {
        return -1;
    }
    w->records++;
    return 0;
}

int falcon_flc_writer_close(falcon_flc_writer_t *w)
{
    if (!w) {
        return -1;
    }
    int rc = 0;
    if (w->fp) {
        if (fflush(w->fp) != 0 || flc_write_header(w->fp, w->records) != 0 ||
            fflush(w->fp) != 0) {
            rc = -1;
        }
        if (fclose(w->fp) != 0) {
            rc = -1;
        }
        w->fp = NULL;
    }
    free(w);
    return rc;
}

long falcon_flc_replay_file(const char *path,
                            falcon_flc_record_cb cb,
                            void *user)
{
    if (!path || !path[0]) {
        return -1;
    }
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        return -1;
    }
    uint8_t hdr[16];
    if (fread(hdr, 1, sizeof(hdr), fp) != sizeof(hdr) ||
        memcmp(hdr, FALCON_FLC_MAGIC_STR, 4) != 0 ||
        flc_get_be16(hdr + 4) != (uint16_t)FALCON_FLC_VERSION) {
        fclose(fp);
        return -1;
    }
    uint32_t expected = flc_get_be32(hdr + 8);
    long count = 0;
    uint8_t rh[8];
    for (;;) {
        size_t got = fread(rh, 1, sizeof(rh), fp);
        if (got == 0) {
            break;
        }
        if (got != sizeof(rh)) {
            fclose(fp);
            return -1;
        }
        uint32_t len = flc_get_be32(rh + 0);
        uint32_t ts = flc_get_be32(rh + 4);
        if (len == 0 || len > 0x100000u) {
            fclose(fp);
            return -1;
        }
        uint8_t *buf = (uint8_t *)malloc(len);
        if (!buf) {
            fclose(fp);
            return -1;
        }
        if (fread(buf, 1, len, fp) != len) {
            free(buf);
            fclose(fp);
            return -1;
        }
        if (cb) {
            cb(buf, len, ts, user);
        }
        free(buf);
        count++;
    }
    fclose(fp);
    if (expected != 0u && (uint32_t)count != expected) {
        return -1;
    }
    return count;
}

#define FALCON_TELEM_WIRE_SIZE 36u

int falcon_telemetry_encode(const falcon_telemetry_t *t, uint8_t *out_buf, size_t max_len)
{
    if (!t || !out_buf || max_len < FALCON_TELEM_WIRE_SIZE) {
        return -1;
    }
    put_be32(out_buf + 0, FALCON_TELEM_MAGIC);
    out_buf[4] = t->frame_type;
    out_buf[5] = t->power_mode;
    out_buf[6] = t->tx_power;
    out_buf[7] = t->mcs;
    out_buf[8] = t->bw_mhz;
    out_buf[9] = t->channel;
    out_buf[10] = t->stbc;
    out_buf[11] = t->fec_k;
    out_buf[12] = t->fec_n;
    out_buf[13] = t->health_committed;
    put_be16(out_buf + 14, (uint16_t)t->soc_temp_c_x10);
    put_be16(out_buf + 16, t->fps_x10);
    out_buf[18] = t->rf_state;
    out_buf[19] = t->vbat_dv;
    put_be32(out_buf + 20, t->bitrate_kbps);
    put_be32(out_buf + 24, t->waybeam_drop_cnt);
    put_be32(out_buf + 28, t->uptime_s);
    put_be32(out_buf + 32, t->rollback_cnt);
    return (int)FALCON_TELEM_WIRE_SIZE;
}

int falcon_telemetry_decode(const uint8_t *buf, size_t len, falcon_telemetry_t *out)
{
    if (!buf || !out || len < FALCON_TELEM_WIRE_SIZE) {
        return -1;
    }
    uint32_t magic = get_be32(buf + 0);
    if (magic != FALCON_TELEM_MAGIC || buf[4] != FALCON_FRAME_TYPE_TELEMETRY) {
        return -1;
    }
    out->magic = magic;
    out->frame_type = buf[4];
    out->power_mode = buf[5];
    out->tx_power = buf[6];
    out->mcs = buf[7];
    out->bw_mhz = buf[8];
    out->channel = buf[9];
    out->stbc = buf[10];
    out->fec_k = buf[11];
    out->fec_n = buf[12];
    out->health_committed = buf[13];
    out->soc_temp_c_x10 = (int16_t)get_be16(buf + 14);
    out->fps_x10 = get_be16(buf + 16);
    out->rf_state = buf[18];
    out->vbat_dv = buf[19];
    out->bitrate_kbps = get_be32(buf + 20);
    out->waybeam_drop_cnt = get_be32(buf + 24);
    out->uptime_s = get_be32(buf + 28);
    out->rollback_cnt = get_be32(buf + 32);
    return 0;
}
