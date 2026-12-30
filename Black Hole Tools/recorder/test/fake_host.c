/* Loads entry.so the way Tinkerglass's loader does, with settings from a file. SPDX-License-Identifier: AGPL-3.0-or-later */
#include <dlfcn.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <stdlib.h>
#include "tg.h"
static const char *root;
static void lg(char l, const char *c, const char *f, ...) { va_list a; va_start(a, f); printf("%c %s ", l, c); vprintf(f, a); puts(""); fflush(stdout); va_end(a); }
static int cfg(const char *m, const char *k, char *o, int n) {
    (void)m; char p[300], s[128]; snprintf(p, sizeof p, "%s/conf", root); FILE *f = fopen(p, "r"); int r = -1;
    while (f && fgets(s, sizeof s, f)) { s[strcspn(s, "\n")] = 0; size_t kl = strlen(k); if (!strncmp(s, k, kl) && s[kl] == '=') r = snprintf(o, (size_t)n, "%s", s + kl + 1); }
    if (f) fclose(f);
    return r;
}
static int path(int kind, const char *m, char *o, int n) { static const char *d[] = { "", "run", "data", "config", "files" }; return snprintf(o, (size_t)n, "%s/%s/%s", root, d[kind], m ? m : "black_hole"); }
int main(int c, char **v) {
    (void)c; root = v[1];
    static tg_host h = { .sdk = "1", .mod_id = "black_hole", .log = lg, .cfg_get = cfg, .path = path };
    void *so = dlopen(v[2], RTLD_NOW); if (!so) { puts(dlerror()); return 1; }
    int (*init)(const tg_host *) = (int (*)(const tg_host *))dlsym(so, "tg_mod_init"); void (*chg)(int) = (void (*)(int))dlsym(so, "tg_mod_changed");
    if (init(&h)) return 2;
    char b[8]; while (read(0, b, 1) == 1) chg(TG_CHANGED_CONFIG);
    _exit(0);
}
