/* Stand-in for the two questions WTFOS's menu code asks DJI's libmmscore.so: which entry is chosen, and how many there are. */
#include <stdint.h>
extern int v2_selected, v2_size; 
uint32_t _ZN13MMSMenuWidget11getSelectedEv(void *t) { (void)t; return (uint32_t)v2_selected; }
unsigned _ZN13MMSMenuWidget7getSizeEv(void *t) { (void)t; return (unsigned)v2_size; }
