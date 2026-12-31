// The Ascent goggles' screen, video chip and key chip, for the emulator: used
// in place of platform/ascent.cpp when built with -DKESTREL_EMULATOR=ON. The
// menu goes into the file /dev/shm/fb0; /dev/shm/hw (emulator_hw.h) says
// whether a picture is on the air. Everything else is the goggles' own code.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "platform/software.hpp"
#include "platform/emulator_hw.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstring>
#include <fcntl.h>
#include <linux/i2c-dev.h>
#include <linux/i2c.h>
#include <mutex>
#include <sys/mman.h>
#include <thread>
#include <time.h>
#include <unistd.h>

namespace {
void *map_file(const char *path, size_t len) {
    const int fd = open(path, O_RDWR | O_CLOEXEC);
    void *p = fd < 0 ? MAP_FAILED : mmap(nullptr, len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (fd >= 0) close(fd);
    return p == MAP_FAILED ? nullptr : p;
}
hw_t *hw() { static hw_t *h = static_cast<hw_t *>(map_file(HW_PATH, sizeof(hw_t))); return h; }
uint64_t now_us() { timespec t{}; clock_gettime(CLOCK_MONOTONIC, &t); return uint64_t(t.tv_sec) * 1000000 + uint64_t(t.tv_nsec) / 1000; }

class EmuScreen : public display::PlaneScreen {
  public:
    EmuScreen(int w, int h, int hz, std::atomic<bool> *stop) : w_(unsigned(w)), h_(unsigned(h)), hz_(hz), stop_(stop) {
        fb_ = static_cast<uint32_t *>(map_file(FB_PATH, FB_LEN));
        if (!fb_ || !hw()) throw display::ScreenError("The emulator's screen is missing: this program runs only inside the goggles emulator");
        std::memset(fb_, 0, size_t(w_) * h_ * 4);
        hw()->w = w_; hw()->h = h_; hw()->alpha = 1; hw()->video = 0; ++hw()->pushes;
    }
    ~EmuScreen() override { if (hw()) hw()->video = 0; }
    bool supports_mode(display::AscentMode m) const override { return m == display::AscentMode{1080, 60}; }   // the goggles' one panel
    bool place_ui(unsigned x, unsigned y, unsigned w, unsigned h) override { if (x + w > w_ || y + h > h_) return false; x_ = x; y_ = y; return true; }
    void overlay(const uint32_t *p, unsigned w, unsigned h) override { overlay_damage(p, w, h, {{0, 0, int(w), int(h)}}); }
    void overlay_damage(const uint32_t *p, unsigned w, unsigned h, const std::vector<base::Damage> &d) override {
        for (const auto &r : d) {
            const int x1 = std::max(0, r.x), x2 = std::min(int(std::min(w, w_ - x_)), r.x + r.width), y2 = std::min(int(std::min(h, h_ - y_)), r.y + r.height);
            for (int y = std::max(0, r.y); x1 < x2 && y < y2; ++y) std::memcpy(fb_ + size_t(unsigned(y) + y_) * w_ + x_ + x1, p + size_t(y) * w + x1, size_t(x2 - x1) * 4);
        }
        ++hw()->pushes; ++overlays_;
    }
    void hold_video(bool on) override { hold_ = on; }
    void keep_last_picture(bool on) override { keep_ = on; }
    void queue_frame(std::shared_ptr<DecodedUnit>) override {}   // no video chip: the emulator draws the picture itself, under the menu
    void request_flush() override { hw()->video = 0; }
    VideoStats video_stats() const override {
        VideoStats s; const uint64_t t = last_; if (!t) return s;
        s.stamp_us = s.pts_us = t; s.width = 1920; s.height = 1080; s.fps = hz_; s.frames = frames_; return s;
    }
    void run() override {
        while (!stop_ || !*stop_) {
            std::this_thread::sleep_for(std::chrono::microseconds(16667));
            if (hw()->signal && !hold_) { last_ = now_us(); ++frames_; hw()->video = 1; }   // a picture has come over the air
            else if (hw()->video && !hold_ && !keep_ && now_us() - last_ > 2000000) hw()->video = 0;
        }
    }
    uint64_t presented() const override { return frames_ + overlays_; }
    uint64_t overlay_presented() const override { return overlays_; }
    bool failed() const override { return false; }
  private:
    unsigned w_, h_, x_ = 0, y_ = 0; int hz_; std::atomic<bool> *stop_; uint32_t *fb_ = nullptr;
    std::atomic<uint64_t> frames_{0}, overlays_{0}, last_{0}; std::atomic<bool> hold_{false}, keep_{false};
};

// No video chip: a recording can't be played.
class EmuDecoder : public Vdec {
  public:
    void feed_packet_to_decoder(void *, int, int64_t, uint64_t, uint8_t, uint32_t, uint32_t, bool) override {}
    void cleanup() override { end_ = true; }
    void run_frame() override { while (!end_) std::this_thread::sleep_for(std::chrono::milliseconds(20)); }
  private:
    std::atomic<bool> end_{false};
};
} // namespace

// The key chip on the goggles' I2C bus (bsp/ascent_panel.hpp, gnd401): the
// emulator writes what it would read into /dev/shm/hw. Linked with --wrap=ioctl.
extern "C" int __real_ioctl(int fd, unsigned long request, ...);
extern "C" int __wrap_ioctl(int fd, unsigned long request, ...) {
    va_list a; va_start(a, request); void *arg = va_arg(a, void *); va_end(a);
    if (request != I2C_RDWR || !hw()) return __real_ioctl(fd, request, arg);
    const auto *t = static_cast<i2c_rdwr_ioctl_data *>(arg); unsigned reg = 0;
    for (unsigned i = 0; i < t->nmsgs; ++i) {
        const auto &m = t->msgs[i];
        if (!(m.flags & I2C_M_RD)) { if (m.len) reg = m.buf[0]; continue; }
        for (unsigned k = 0; k < m.len; ++k) m.buf[k] = hw()->i2c[1][m.addr & 127][(reg + k) & 255];
    }
    return int(t->nmsgs);
}

namespace platform {
std::shared_ptr<Vdec> make_software_decoder(const SoftwareSetup &, VideoCodec, std::shared_ptr<hal::FrameSink>, std::atomic<bool> *) { return std::make_shared<EmuDecoder>(); }
SoftwareReceiver make_software_receiver(const SoftwareSetup &c, VideoCodec codec, std::atomic<bool> *stop) {
    SoftwareReceiver r;
    r.screen = std::make_shared<EmuScreen>(c.display_width, c.display_height, c.display_hz, stop);
    r.decoder = make_software_decoder(c, codec, r.screen, stop);
    return r;
}
} // namespace platform
