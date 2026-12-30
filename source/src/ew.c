/* Stand-in for DJI's menu library: only what the stand-in menu itself needs. */
__attribute__((visibility("default"))) int EwProcessSignals(void) { return 0; }
__attribute__((visibility("default"))) int buzzer_play(int n) { (void)n; return 0; }
