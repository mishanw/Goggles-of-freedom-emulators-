#pragma once
#include <stdint.h>
int vdec_open(void *cfg), vdec_start(void *cfg), vdec_decstrm(void **req), vdec_stop(void), vdec_close(void);
void vdec_say(const char *what);
