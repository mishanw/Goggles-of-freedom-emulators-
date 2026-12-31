/* The emulator's stand-in for DJI's libduml_vcodec.so: the names; the pretend chip is in libduml_hal.so (vdec.c). SPDX: MIT */
#define API __attribute__((visibility("default")))
int g3_vdec_decstrm(void *dev, void **req);
API int duss_hal_attach_vdec(void) { return 0; }
API int duss_hal_detach_vdec(void) { return 0; }
API int duss_hal_vdec_decstrm(void *dev, void **req) { return g3_vdec_decstrm(dev, req); }
