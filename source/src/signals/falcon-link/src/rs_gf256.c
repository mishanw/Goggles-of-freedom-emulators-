#include "falcon_link.h"

#include <string.h>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <pthread.h>
#endif

/* GF(2^8) with primitive polynomial 0x11d (x^8 + x^4 + x^3 + x^2 + 1) */
static uint8_t g_gf_exp[512];
static uint8_t g_gf_log[256];
static uint8_t g_gf_mul_tbl[256][256];

static void gf_init_tables(void)
{
    uint16_t x = 1;
    g_gf_log[0] = 0;
    for (int i = 0; i < 255; i++) {
        g_gf_exp[i] = (uint8_t)x;
        g_gf_exp[i + 255] = (uint8_t)x;
        g_gf_log[x] = (uint8_t)i;
        x <<= 1;
        if (x & 0x100u) {
            x ^= 0x11du;
        }
    }
    g_gf_exp[510] = g_gf_exp[0];
    g_gf_exp[511] = g_gf_exp[1];

    memset(g_gf_mul_tbl[0], 0, 256);
    for (int a = 1; a < 256; a++) {
        g_gf_mul_tbl[a][0] = 0;
        for (int b = 1; b < 256; b++) {
            g_gf_mul_tbl[a][b] = g_gf_exp[(int)g_gf_log[a] + (int)g_gf_log[b]];
        }
    }
}

#if defined(_WIN32)
static INIT_ONCE g_gf_once = INIT_ONCE_STATIC_INIT;
static BOOL CALLBACK gf_once_cb(PINIT_ONCE once, PVOID param, PVOID *ctx)
{
    (void)once;
    (void)param;
    (void)ctx;
    gf_init_tables();
    return TRUE;
}
static void gf_ensure_init(void)
{
    (void)InitOnceExecuteOnce(&g_gf_once, gf_once_cb, NULL, NULL);
}
#else
static pthread_once_t g_gf_once = PTHREAD_ONCE_INIT;
static void gf_ensure_init(void)
{
    (void)pthread_once(&g_gf_once, gf_init_tables);
}
#endif

static inline uint8_t gf_mul(uint8_t a, uint8_t b)
{
    return g_gf_mul_tbl[a][b];
}

static inline uint8_t gf_inv(uint8_t a)
{
    if (a == 0) {
        return 0;
    }
    return g_gf_exp[255 - (int)g_gf_log[a]];
}

static uint8_t gf_pow(uint8_t base, uint8_t exp)
{
    if (exp == 0) {
        return 1;
    }
    if (base == 0) {
        return 0;
    }
    int s = ((int)g_gf_log[base] * (int)exp) % 255;
    return g_gf_exp[s];
}

static int gf_invert_matrix(uint8_t *m, uint8_t dim)
{
    uint8_t aug[FALCON_FEC_MAX_K][FALCON_FEC_MAX_K * 2];

    for (uint8_t r = 0; r < dim; r++) {
        for (uint8_t c = 0; c < dim; c++) {
            aug[r][c] = m[(size_t)r * dim + c];
            aug[r][c + dim] = (r == c) ? 1u : 0u;
        }
    }

    for (uint8_t col = 0; col < dim; col++) {
        uint8_t pivot = col;
        while (pivot < dim && aug[pivot][col] == 0) {
            pivot++;
        }
        if (pivot == dim) {
            return -1;
        }
        if (pivot != col) {
            for (uint8_t c = 0; c < dim * 2u; c++) {
                uint8_t tmp = aug[col][c];
                aug[col][c] = aug[pivot][c];
                aug[pivot][c] = tmp;
            }
        }

        uint8_t inv_p = gf_inv(aug[col][col]);
        if (inv_p != 1u) {
            const uint8_t *mul_row = g_gf_mul_tbl[inv_p];
            for (uint8_t c = 0; c < dim * 2u; c++) {
                aug[col][c] = mul_row[aug[col][c]];
            }
        }

        for (uint8_t r = 0; r < dim; r++) {
            if (r == col || aug[r][col] == 0) {
                continue;
            }
            uint8_t factor = aug[r][col];
            const uint8_t *mul_row = g_gf_mul_tbl[factor];
            for (uint8_t c = 0; c < dim * 2u; c++) {
                aug[r][c] ^= mul_row[aug[col][c]];
            }
        }
    }

    for (uint8_t r = 0; r < dim; r++) {
        for (uint8_t c = 0; c < dim; c++) {
            m[(size_t)r * dim + c] = aug[r][c + dim];
        }
    }
    return 0;
}

static void gf_addmul_slice(uint8_t *restrict dst,
                            const uint8_t *restrict src,
                            uint8_t coeff,
                            size_t len)
{
    if (coeff == 0) {
        return;
    }
    if (coeff == 1) {
        for (size_t i = 0; i < len; i++) {
            dst[i] ^= src[i];
        }
        return;
    }
    const uint8_t *restrict tbl = g_gf_mul_tbl[coeff];
    for (size_t i = 0; i < len; i++) {
        dst[i] ^= tbl[src[i]];
    }
}

int falcon_rs_init(falcon_rs_t *rs, uint8_t k, uint8_t n)
{
    if (!rs || k == 0 || n < k || k > FALCON_FEC_MAX_K || n > FALCON_FEC_MAX_N) {
        return -1;
    }

    gf_ensure_init();
    rs->k = k;
    rs->n = n;
    memset(rs->gen, 0, sizeof(rs->gen));

    /* Build Vandermonde matrix V[n][k]: V[i][j] = i^j in GF(2^8), 0^0 = 1 */
    uint8_t v[FALCON_FEC_MAX_N][FALCON_FEC_MAX_K];
    uint8_t top_inv[FALCON_FEC_MAX_K * FALCON_FEC_MAX_K];

    for (uint8_t i = 0; i < n; i++) {
        for (uint8_t j = 0; j < k; j++) {
            v[i][j] = gf_pow(i, j);
            if (i < k) {
                top_inv[(size_t)i * k + j] = v[i][j];
            }
        }
    }

    if (gf_invert_matrix(top_inv, k) != 0) {
        return -1;
    }

    /* Systematic G = V * V_top^{-1} */
    for (uint8_t i = 0; i < k; i++) {
        rs->gen[i][i] = 1u;
    }
    for (uint8_t i = k; i < n; i++) {
        for (uint8_t j = 0; j < k; j++) {
            uint8_t acc = 0;
            for (uint8_t t = 0; t < k; t++) {
                acc ^= gf_mul(v[i][t], top_inv[(size_t)t * k + j]);
            }
            rs->gen[i][j] = acc;
        }
    }
    return 0;
}

int falcon_rs_encode(const falcon_rs_t *rs,
                     const uint8_t *const *data_shards,
                     uint8_t *const *parity_shards,
                     size_t shard_len)
{
    if (!rs || !data_shards || (rs->n > rs->k && !parity_shards)) {
        return -1;
    }
    if (rs->k == 0 || rs->n < rs->k || rs->k > FALCON_FEC_MAX_K || rs->n > FALCON_FEC_MAX_N) {
        return -1;
    }

    uint8_t p_cnt = (uint8_t)(rs->n - rs->k);
    for (uint8_t j = 0; j < rs->k; j++) {
        if (!data_shards[j]) {
            return -1;
        }
    }
    for (uint8_t p = 0; p < p_cnt; p++) {
        if (!parity_shards[p]) {
            return -1;
        }
    }
    for (uint8_t p = 0; p < p_cnt; p++) {
        uint8_t *dst = parity_shards[p];
        memset(dst, 0, shard_len);
        const uint8_t *row = rs->gen[rs->k + p];
        for (uint8_t j = 0; j < rs->k; j++) {
            gf_addmul_slice(dst, data_shards[j], row[j], shard_len);
        }
    }
    return 0;
}

int falcon_rs_decode(const falcon_rs_t *rs,
                     const uint8_t *const *rx_shards,
                     const uint8_t *rx_indices,
                     uint8_t *const *data_out,
                     size_t shard_len)
{
    if (!rs || !rx_shards || !rx_indices || !data_out) {
        return -1;
    }

    uint8_t k = rs->k;
    uint8_t n = rs->n;
    if (k == 0 || n < k || k > FALCON_FEC_MAX_K || n > FALCON_FEC_MAX_N) {
        return -1;
    }

    /* Map received shards to data positions when possible and check if fast-path applies */
    const uint8_t *present_data[FALCON_FEC_MAX_K];
    uint8_t sub_mat[FALCON_FEC_MAX_K * FALCON_FEC_MAX_K];
    uint64_t seen = 0;
    uint8_t data_present_cnt = 0;

    for (uint8_t j = 0; j < k; j++) {
        present_data[j] = NULL;
        if (!data_out[j]) {
            return -1;
        }
    }

    for (uint8_t r = 0; r < k; r++) {
        uint8_t idx = rx_indices[r];
        if (idx >= n || !rx_shards[r]) {
            return -1;
        }
        uint64_t bit = 1ULL << idx;
        if (seen & bit) {
            return -1; /* duplicate index */
        }
        seen |= bit;
        if (idx < k) {
            present_data[idx] = rx_shards[r];
            data_present_cnt++;
        }
        for (uint8_t c = 0; c < k; c++) {
            sub_mat[(size_t)r * k + c] = rs->gen[idx][c];
        }
    }

    /* Systematic fast path: all k data shards arrived intact */
    if (data_present_cnt == k) {
        for (uint8_t j = 0; j < k; j++) {
            if (data_out[j] != present_data[j]) {
                memcpy(data_out[j], present_data[j], shard_len);
            }
        }
        return 0;
    }

    if (gf_invert_matrix(sub_mat, k) != 0) {
        return -1;
    }

    for (uint8_t j = 0; j < k; j++) {
        if (present_data[j]) {
            if (data_out[j] != present_data[j]) {
                memcpy(data_out[j], present_data[j], shard_len);
            }
            continue;
        }
        uint8_t *dst = data_out[j];
        memset(dst, 0, shard_len);
        const uint8_t *inv_row = &sub_mat[(size_t)j * k];
        for (uint8_t r = 0; r < k; r++) {
            gf_addmul_slice(dst, rx_shards[r], inv_row[r], shard_len);
        }
    }
    return 0;
}
