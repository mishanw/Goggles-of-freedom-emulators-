/* Writes DJI-style lines to /blackbox/system/system.log from readings in a file, at their real pace:
 * battery, fan, temperatures. Starts a new file and renames the old ones like DJI's logger, also on SIGHUP (for tests). argv: csv [max bytes] */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#define P "/blackbox/system/system.log"
static double last[16]; static const char *const N[] = { "battery_charge", "battery_charging", "battery_current_raw", "battery_temp", "battery_voltage", "fan_duty", "fan_target", "fan_speed",
    "dji_e3t_group_temp", "dji_s2_group_temp", "dji_rf_group_temp", "dji_panel_group_temp" };
static FILE *f; static long lim = 20000000; static volatile sig_atomic_t g_hup; static void on_hup(int s) { (void)s; g_hup = 1; }
static void put(const char *l) {
    fputs(l, f); fflush(f);
    if (ftell(f) < lim && !g_hup) return;
    g_hup = 0;
    fclose(f); char a[64], c[64]; for (int i = 4; i >= 0; i--) { if (i) snprintf(a, 64, P ".%d", i); else strcpy(a, P); snprintf(c, 64, P ".%d", i + 1); rename(a, c); }
    f = fopen(P, "a");
}
static void line(const char *pid, char lv, const char *tag, const char *msg) {
    struct timespec t; clock_gettime(CLOCK_REALTIME, &t); struct tm m; gmtime_r(&t.tv_sec, &m); char b[40]; strftime(b, sizeof b, "%m-%d %H:%M:%S", &m);
    char l[600]; snprintf(l, sizeof l, "%s.%03ld %s %c %-8s: %s\n", b, t.tv_nsec / 1000000, pid, lv, tag, msg); put(l);
}
/* a day of the year is enough: the log has no year. Returns ms, or -1 if the line has no time in front */
static long long stamp(const char *l) {
    int mo, d, h, mi, se, ms, n = 0; static const int days[] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
    if (sscanf(l, "%2d-%2d %2d:%2d:%2d.%3d%n", &mo, &d, &h, &mi, &se, &ms, &n) != 6 || n != 18 || mo < 1 || mo > 12) return -1;
    return ((((days[mo - 1] + d) * 24LL + h) * 60 + mi) * 60 + se) * 1000 + ms;
}
/* real lines at the pace they were written, with the time of now in front. Its clock may jump: a step back or of over 60 s takes no time */
static void replay(FILE *in) {
    static char b[4096]; long long last = -1, at = 0, t; struct timespec s; clock_gettime(CLOCK_MONOTONIC, &s);
    while (fgets(b, sizeof b, in)) {
        if ((t = stamp(b)) >= 0) { if (last >= 0 && t > last && t - last < 60000) at += t - last; last = t; }
        long ns = s.tv_nsec + (long)(at % 1000) * 1000000; struct timespec w = { s.tv_sec + (time_t)(at / 1000) + ns / 1000000000, ns % 1000000000 }, r; clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &w, NULL);
        if (t >= 0) { clock_gettime(CLOCK_REALTIME, &r); struct tm m; gmtime_r(&r.tv_sec, &m); char q[40]; strftime(q, sizeof q, "%m-%d %H:%M:%S", &m); fprintf(f, "%s.%03ld", q, r.tv_nsec / 1000000); }
        put(t >= 0 ? b + 18 : b);
    }
    for (;;) pause();
}
int main(int c, char **v) {
    if (c < 2) return 2; signal(SIGHUP, on_hup); if (c > 2) lim = atol(v[2]); mkdir("/blackbox/system", 0755); f = fopen(P, "a"); int cnt = 0; FILE *rp = fopen("/tmp/inbox/replay/system.log", "r"); if (rp && f) replay(rp); char b[512], m[400];
    for (;;) {
        FILE *in = fopen(v[1], "r"); if (!in || !f) return 1; struct timespec s; clock_gettime(CLOCK_MONOTONIC, &s);
        while (fgets(b, sizeof b, in)) {
            char *p = b, *q[8] = { 0 }; int n = 0; while (p && n < 8) q[n++] = strsep(&p, ","); if (n < 5 || strcmp(q[1], "metric") || !*q[3]) continue;
            int k = 0; while (k < 12 && strcmp(N[k], q[2])) k++; if (k == 12) continue; last[k] = atof(q[3]); long at = atol(q[0]);
            struct timespec w = { s.tv_sec + at / 1000, s.tv_nsec + at % 1000 * 1000000 }; if (w.tv_nsec >= 1000000000) { w.tv_nsec -= 1000000000; w.tv_sec++; } clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &w, NULL);
            if (k == 0) { snprintf(m, sizeof m, "1,10,real_soc:%.0f,bat_on_charge:%.0f,full_capacity:0,batery_circle_time:0,current:%.0f,temperature:%.0f,bat_in_pos:0,authen_state:1,len:43", last[0], last[1], last[2], last[3] * 10); line(" 1229  1229", 'I', "DUSS7F", m); }
            else if (k == 4) { snprintf(m, sizeof m, "[app_utils] handleGetBatteryInfoCb() line 71: IntegratedBatteryManager: get battery dynamic info: voltage[%.0fmv], percent[%.0f], temp[%.0f]", last[4], last[0], last[3] * 10); line(" 2371  2434", 'I', "DUSS70", m); }
            else if (k == 7) { snprintf(m, sizeof m, "fan capture cnt[1:%d]: period[10000000], cycle[5000000], duty[%.0f], target[%.0f], rps[%.0f], rpm[%.0f]", cnt++, last[5], last[6], last[7] / 60, last[7]); line("  973  1655", 'I', "DUSS5A", m); }
            else if (k >= 8) { static const char *const g[] = { "e3t", "s2", "rf", "panel" }; char t[64]; snprintf(t, 64, "%s_temperature_group", g[k - 8]); snprintf(m, sizeof m, "%32s, 0<-> %.0f,  %.0f, 0, 0, 0", t, last[k] * 10, last[6]); line("  973  1655", 'E', "DUSS5A", m); }
        }
        fclose(in);
    }
}
