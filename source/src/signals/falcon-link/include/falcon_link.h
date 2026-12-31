#ifndef FALCON_LINK_H
#define FALCON_LINK_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FALCON_MAGIC          0xFA1Cu
#define FALCON_PROTO_VER      2u

#define FALCON_SUBBLOCK_SIZE  256u
#define FALCON_HDR_SIZE       12u
#define FALCON_PAYLOAD_SIZE   242u
#define FALCON_CRC_SIZE       2u

#define FALCON_FEC_MAX_K      56u
#define FALCON_FEC_MAX_N      64u

#define FALCON_STREAM_VIDEO     0u
#define FALCON_STREAM_TELEMETRY 1u
#define FALCON_STREAM_MSP       2u

/* Air RF states reported in telemetry and HTTP /api/status */
#define FALCON_RF_STATE_FLIGHT       0u
#define FALCON_RF_STATE_USB_SAFE_OFF 1u
#define FALCON_RF_STATE_USB_BENCH_ON 2u
#define FALCON_RF_STATE_SAFE_MODE    3u
#define FALCON_RF_STATE_FLASH_PREP   4u

/* ver_flags low nibble bits (high nibble is protocol version 2) */
#define FALCON_FLAG_TELEMETRY 0x01u
#define FALCON_FLAG_IDR       0x02u
#define FALCON_FLAG_SOF       0x04u
#define FALCON_FLAG_EOF       0x08u

/* Telemetry frame_type */
#define FALCON_FRAME_TYPE_VIDEO     0u
#define FALCON_FRAME_TYPE_TELEMETRY 1u

/* Power modes */
#define FALCON_POWER_MODE_FLIGHT    0u
#define FALCON_POWER_MODE_USB_BENCH 1u

#define FALCON_TELEM_MAGIC    0x544C4D32u /* "TLM2" */

typedef struct {
    uint16_t magic;
    uint8_t  ver_flags;
    uint8_t  stream_id;
    uint32_t block_id;
    uint8_t  sub_idx;
    uint8_t  fec_k;
    uint8_t  fec_n;
    uint8_t  valid_len;
} falcon_sbi_hdr_t;

typedef struct {
    uint32_t magic;            /* FALCON_TELEM_MAGIC */
    uint8_t  frame_type;       /* FALCON_FRAME_TYPE_TELEMETRY (1) */
    uint8_t  power_mode;       /* FALCON_POWER_MODE_FLIGHT / USB_BENCH */
    uint8_t  tx_power;
    uint8_t  mcs;
    uint8_t  bw_mhz;           /* 10 or 20 */
    uint8_t  channel;
    uint8_t  stbc;
    uint8_t  fec_k;
    uint8_t  fec_n;
    uint8_t  health_committed;
    int16_t  soc_temp_c_x10;   /* tenths of deg C */
    uint16_t fps_x10;          /* tenths of fps */
    uint8_t  rf_state;         /* FALCON_RF_STATE_* */
    uint8_t  vbat_dv;          /* LiPo battery voltage in decivolts (0=unavailable) */
    uint32_t bitrate_kbps;
    uint32_t waybeam_drop_cnt;
    uint32_t uptime_s;
    uint32_t rollback_cnt;
} falcon_telemetry_t;

/* Precomputed systematic Reed-Solomon codec over GF(2^8) (poly 0x11d) */
typedef struct {
    uint8_t k;
    uint8_t n;
    /* Systematic generator matrix G[n][k] (row i, col j) */
    uint8_t gen[FALCON_FEC_MAX_N][FALCON_FEC_MAX_K];
} falcon_rs_t;

/* CRC16-CCITT (poly 0x1021, init 0xFFFF, MSB-first) */
uint16_t falcon_crc16_ccitt(const uint8_t *data, size_t len);

/* Initialize systematic Vandermonde RS encoder/decoder for (k, n).
 * Returns 0 on success, -1 on invalid k/n. */
int falcon_rs_init(falcon_rs_t *rs, uint8_t k, uint8_t n);

/* Encode k data shards (each shard_len bytes) to produce (n - k) parity shards
 * into parity_out[0 .. (n-k-1)]. Returns 0 on success, -1 on error. */
int falcon_rs_encode(const falcon_rs_t *rs,
                     const uint8_t *const *data_shards,
                     uint8_t *const *parity_shards,
                     size_t shard_len);

/* Reconstruct missing data shards in-place given k valid shards.
 * shards[0..k-1] points to the k received shard buffers (each shard_len bytes),
 * shard_indices[0..k-1] gives each received shard's index in [0, n-1].
 * On return, data_out[0..k-1] contains all k reconstructed data shards.
 * data_out buffers may be caller-allocated (each shard_len bytes).
 * Returns 0 on success, -1 if singular or invalid inputs. */
int falcon_rs_decode(const falcon_rs_t *rs,
                     const uint8_t *const *rx_shards,
                     const uint8_t *rx_indices,
                     uint8_t *const *data_out,
                     size_t shard_len);

/* Encode a payload buffer (len <= k * FALCON_PAYLOAD_SIZE) into n 256-byte
 * SBI sub-blocks written consecutively into out_subblocks (must hold
 * out_n * FALCON_SUBBLOCK_SIZE bytes).
 * Adjusts effective k to ceil(len / 242) when len < k * 242 (minimum 1)
 * while preserving parity count (n - k), unless keep_fixed_k != 0.
 * With keep_fixed_k != 0 the payload must be at least (k - 1) * 242 bytes so only the
 * final data shard can be partial; shorter fixed-k payloads return -1.
 * Returns number of generated sub-blocks (out_n) on success, -1 on error. */
int falcon_block_encode(uint32_t block_id,
                        uint8_t stream_id,
                        uint8_t flags,
                        uint8_t fec_k,
                        uint8_t fec_n,
                        int keep_fixed_k,
                        const uint8_t *payload,
                        size_t payload_len,
                        uint8_t *out_subblocks,
                        size_t max_subblocks);

/* Validate and parse a single 256-byte sub-block.
 * Returns 0 if valid (fills *hdr and points *payload_out to subblock+12),
 * -1 if magic/version/bounds/CRC16 check fails. */
int falcon_sbi_validate_subblock(const uint8_t *subblock,
                                 falcon_sbi_hdr_t *hdr,
                                 const uint8_t **payload_out);

/* Callback invoked when a valid sub-block is salvaged from a packet. */
typedef void (*falcon_sbi_subblock_cb)(const falcon_sbi_hdr_t *hdr,
                                       const uint8_t *payload,
                                       void *user);

/* Walk an 802.11 RX payload strictly at 256-byte fixed offsets (0, 256, 512, ...).
 * NEVER trusts any length field inside the packet to advance offsets.
 * Returns count of valid sub-blocks salvaged. */
size_t falcon_sbi_parse_packet(const uint8_t *pkt,
                               size_t pkt_len,
                               falcon_sbi_subblock_cb cb,
                               void *user);

/* Receiver FEC block ring (no frame-reorder queue; flushes immediately on k shards) */
#define FALCON_RX_SLOTS 16u
#define FALCON_RS_CACHE_SLOTS 4u

typedef struct {
    uint8_t    valid;
    uint8_t    k;
    uint8_t    n;
    falcon_rs_t rs;
} falcon_rs_cache_slot_t;

typedef struct {
    uint32_t block_id;
    uint8_t  stream_id;
    uint8_t  flags;
    uint8_t  fec_k;
    uint8_t  fec_n;
    uint8_t  last_valid_len;
    uint8_t  have_last_len;
    uint8_t  received_count;
    uint8_t  emitted;
    uint8_t  active;
    uint64_t shard_mask;
    uint8_t  rx_indices[FALCON_FEC_MAX_K];
    uint8_t  shards[FALCON_FEC_MAX_K][FALCON_PAYLOAD_SIZE];
} falcon_rx_slot_t;

typedef void (*falcon_block_cb)(uint32_t block_id,
                                uint8_t stream_id,
                                uint8_t flags,
                                const uint8_t *data,
                                size_t len,
                                void *user);

typedef struct {
    falcon_rx_slot_t slots[FALCON_RX_SLOTS];
    uint32_t next_slot_seq;
    uint32_t last_emitted_block_id;
    int      has_emitted;
    falcon_block_cb on_block;
    void    *user;
    /* Stats */
    uint64_t subblocks_valid;
    uint64_t subblocks_dup;
    uint64_t blocks_completed;
    uint64_t blocks_fec_recovered;
    uint64_t blocks_dropped;
    /* Scratch decode buffer */
    uint8_t  out_buf[FALCON_FEC_MAX_K * FALCON_PAYLOAD_SIZE];
    /* Per-decoder RS matrix cache (no shared mutable globals) */
    falcon_rs_cache_slot_t rs_cache[FALCON_RS_CACHE_SLOTS];
    uint32_t rs_cache_next;
} falcon_rx_ctx_t;

void falcon_rx_init(falcon_rx_ctx_t *ctx, falcon_block_cb cb, void *user);

/* Feed a validated sub-block into the FEC receiver. Flushes via on_block
 * immediately once fec_k unique shards arrive. */
void falcon_rx_feed_subblock(falcon_rx_ctx_t *ctx,
                             const falcon_sbi_hdr_t *hdr,
                             const uint8_t *payload);

/* Convenience: parse an entire packet at 256-byte offsets and feed all valid
 * sub-blocks into ctx. Returns number of valid sub-blocks in packet. */
size_t falcon_rx_feed_packet(falcon_rx_ctx_t *ctx,
                             const uint8_t *pkt,
                             size_t pkt_len);

/* SDR sub-block salvage entry point: ingest raw payload bytes directly from a
 * Sparrow2 / devourer RX buffer WITHOUT requiring an 802.11 MAC FCS pass.
 * Walks strictly at 256-byte offsets and relies only on per-sub-block CRC16
 * and RS FEC. Returns number of valid sub-blocks accepted. */
size_t falcon_rx_feed_raw_payload(falcon_rx_ctx_t *ctx,
                                  const uint8_t *payload,
                                  size_t len);

/* Falcon Link Capture (.flc) binary container.
 * Frozen layout (big-endian): 16-byte file header:
 *   magic[4]="FLC2", version[2]=1, reserved[2]=0, record_count[4], reserved[4]=0
 * followed by records:
 *   payload_len[4], timestamp_ms[4], payload[payload_len]
 * Each payload is one raw received falcon-link SBI packet (multiple of 256B). */
#define FALCON_FLC_MAGIC_STR "FLC2"
#define FALCON_FLC_VERSION   1u

typedef struct falcon_flc_writer falcon_flc_writer_t;

falcon_flc_writer_t *falcon_flc_writer_open(const char *path);
int falcon_flc_writer_append(falcon_flc_writer_t *w,
                             const uint8_t *payload,
                             size_t len,
                             uint32_t timestamp_ms);
/* Finalizes the header record_count and closes the file. Returns 0 on success. */
int falcon_flc_writer_close(falcon_flc_writer_t *w);

typedef void (*falcon_flc_record_cb)(const uint8_t *payload,
                                     size_t len,
                                     uint32_t timestamp_ms,
                                     void *user);
/* Replays all records in order. Returns record count, or -1 on invalid file. */
long falcon_flc_replay_file(const char *path,
                            falcon_flc_record_cb cb,
                            void *user);

/* Serialize telemetry struct into a 242-byte (or <= 242B) wire buffer.
 * Returns encoded byte length (36 bytes) on success, -1 on error. */
int falcon_telemetry_encode(const falcon_telemetry_t *t,
                            uint8_t *out_buf,
                            size_t max_len);

/* Deserialize telemetry struct from wire buffer.
 * Returns 0 on success, -1 if invalid magic/length/frame_type. */
int falcon_telemetry_decode(const uint8_t *buf,
                            size_t len,
                            falcon_telemetry_t *out);

#ifdef __cplusplus
}
#endif

#endif /* FALCON_LINK_H */
