/* The emulator's screen hardware: eight layers in shared memory. Writers: libduml_hal.so. Reader: g3panel. */
#include <stdint.h>
#define PL_N 8
#define PL_BYTES (2048 * 1080 * 4)
#define PL_PATH "/dev/g3/planes"
typedef struct {
    volatile uint32_t owner, pushes, front, shown;      /* pid; frames pushed; buffer in front; last push the panel drew */
    uint32_t enabled, glb, alpha, order; int32_t x, y;
    struct { uint32_t fmt, w, h, stride, uv; } f[2];    /* fmt: 1 BGRA with alpha, 2 NV12, 3 three bytes a dot, red first, shown dw x dh large (g3live) */
    volatile uint32_t dpid, dfd, dgen; uint32_t dlen;   /* Goggles 2: the picture is drawn straight from the program's own buffer, file dfd of process dpid; dgen: 1 more when it is another buffer; dpid 0: from px */
    uint32_t dw, dh;
    uint8_t pad[4096 - 104];
    uint8_t px[2][PL_BYTES];
} plane_t;
/* The panel's timing, the same for all programs: in the pad of layer 6. Refreshes begin at t0 + n * per; until t0 there is one more at prev. */
typedef struct { volatile uint32_t seq, w[13], mode, n; volatile int64_t t0, prev, per; } tim_t;
#define TIM(G) ((tim_t *)(void *)((G)[6].pad + 8))
