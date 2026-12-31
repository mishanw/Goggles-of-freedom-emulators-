/* Stand-in for DJI's menu library: only what the stand-in menu itself needs. */
__attribute__((visibility("default"))) int EwProcessSignals(void) { return 0; }
__attribute__((visibility("default"))) int buzzer_play(int n) { (void)n; return 0; }
/* The drawing engine's calls that recolouring mods (Themes) look for and take over. The stand-in menu asks EwPackColor for its colours and
 * CoreRoot__DoesNeedUpdate in every round, so a theme colours it too. It has no pictures and no cache of them: those calls have nothing to do. */
#include <stdint.h>
#define EXPORT __attribute__((visibility("default")))
typedef struct { int x1, y1, x2, y2; } rect_t;
static int changed;
EXPORT uint32_t EwPackColor(int r, int g, int b, int a) { return (uint32_t)a << 24 | (uint32_t)b << 16 | (uint32_t)g << 8 | (uint32_t)r; }
EXPORT void EwFillRectangle(void *to, int frame, rect_t clip, rect_t area, uint32_t tl, uint32_t tr, uint32_t br, uint32_t bl, int blend) { (void)to; (void)frame; (void)clip; (void)area; (void)tl; (void)tr; (void)br; (void)bl; (void)blend; }
EXPORT int EwBmpLoadFrame(const void *what, int frame, void *to) { (void)what; (void)frame; (void)to; return 0; }
EXPORT int EwBmpLoadClut(const void *what, void *to) { (void)what; (void)to; return 0; }
EXPORT int EwFlushTasks(void *none) { (void)none; return 0; }
EXPORT int EwCleanSurfaceCache(void) { return 0; }
EXPORT void CoreGroup__InvalidateArea(void *group, rect_t area) { (void)group; (void)area; changed = 1; }
EXPORT int CoreRoot__DoesNeedUpdate(void *root) { (void)root; int was = changed; changed = 0; return was; }
EXPORT uint32_t DuThemeTheme_GetColor(void *theme, int which) { (void)theme; (void)which; return 0; }
/* The outline of DJI's "Select Aircraft" list, which the Analog mod looks for and adds its row to; without it the mod leaves half of itself switched off and
 * its automatic recording crashes the menu when a picture comes (Analog 0.9). The stand-in menu has no such list: nothing here is ever called by it.
 * Where the slots are was learned from Tinkerglass's public contract for firmware 01.00.1600. On pages of its own, because the mod makes them read-only. */
EXPORT void *EwNewStringAnsi(const char *s) { (void)s; return 0; }
EXPORT void *EwShareString(void *s) { return s; }
EXPORT void *EwNewObjectIndirect(const void *what, long arg) { (void)what; (void)arg; return 0; }
EXPORT void EwPostSignal(void *object, void *slot, void *sender) { (void)object; (void)slot; (void)sender; }
EXPORT void *MxBindableMenuItemData_CreateCopy(void *item) { return item; }
EXPORT int DuStatusMenuUavSwitchItemMenuDataSource_Size(void *list) { (void)list; return 0; }
EXPORT void *DuStatusMenuUavSwitchItemMenuDataSource_At(void *list, int i) { (void)list; (void)i; return 0; }
EXPORT void DuStatusMenuUavSwitchDataSource_OnSetToSetUavType(void *self, int i) { (void)self; (void)i; }
EXPORT void DuStatusMenuUavSwitchDataSource_onCommit(void *self, void *sender) { (void)self; (void)sender; }
EXPORT void DuStatusMenuUavSwitchDataSource_DismissCurrentMenu(void *self, void *sender) { (void)self; (void)sender; }
EXPORT void *__vmt_MxBindableMenuItemIndexedImageValue[64], *__vmt_MxMessageBoxMessageBox[64];
EXPORT void *__vmt_DuStatusMenuUavSwitchItemMenuDataSource[45 * 4096 / 8] __attribute__((aligned(4096))) = {
    [11] = (void *)DuStatusMenuUavSwitchItemMenuDataSource_Size, [12] = (void *)DuStatusMenuUavSwitchItemMenuDataSource_At,
    [108008 / 8] = __vmt_MxMessageBoxMessageBox, [179072 / 8] = (void *)DuStatusMenuUavSwitchDataSource_OnSetToSetUavType, [179112 / 8] = (void *)DuStatusMenuUavSwitchDataSource_onCommit };
