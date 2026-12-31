/* From the panel (mouse) to g3init, which owns the goggles' button devices: one of these per event through this pipe. */
#include <linux/input.h>
#include <fcntl.h>
#include <unistd.h>
#define BT_PIPE "/dev/g3/buttons"
/* BT_PAD: Goggles 2's touchpad. BT_GESTURE: g3init makes the finger's movements itself; code 0-3 a swipe up, right, down, left, 4 a tap, 5 a tap with two fingers */
enum { BT_KEYS = 0, BT_STICK = 3, BT_TOUCH = 4, BT_MOTION_KEY = 5, BT_WHEEL = 6, BT_PAD = 7, BT_GESTURE = 100 };
enum { G_UP, G_RIGHT, G_DOWN, G_LEFT, G_TAP, G_TWO };
typedef struct { int dev, type, code, value; } bt_t;
#define PAD_MAX 1319
#define G2_BACK 202
static inline char model(void) { char c[4] = ""; int f = open("/system/etc/g3/model", O_RDONLY | O_CLOEXEC); if (f >= 0) { (void)!read(f, c, 3); close(f); } return c[0] == 'n' || c[0] == 'v' || c[0] == 'i' ? c[0] : c[1]; }      /* '3' Goggles 3, '2' Goggles 2, 'n' Goggles N3, 'v' FPV Goggles V2, 'i' Goggles Integra */
static inline int is_v2(void) { return model() == 'v'; }
static inline int is_n3(void) { return model() == 'n'; }
static inline int is_int(void) { return model() == 'i'; }
static inline int has_pad(void) { return model() == '2'; }                    /* only Goggles 2 has a touchpad */
static inline int is_g2(void) { char m = model(); return m == '2' || m == 'i'; }      /* Goggles 2 and Integra: the same radio (Pigeon), screen and Android; the Integra has the 5D button of the others */
