// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <charconv>
#include <string_view>

// Changes samples before the decoder. Outages preserve the sample clock.
struct Channel {
    int gain = 100, noise = 0, mute = 0, period = 1000, seed = 1, antenna = 0;
    uint32_t state = 1;
    uint64_t index = 0;
    bool configure(int argc, char **argv) {
        for (int i = 2; i < argc; ++i) {
            std::string_view arg(argv[i]);
            auto eq = arg.find('=');
            if (eq == arg.npos) return false;
            auto key = arg.substr(0,eq);
            int value;
            auto end = arg.data()+arg.size();
            auto result = std::from_chars(arg.data()+eq+1,end,value);
            if (result.ec != std::errc() || result.ptr != end || value < 0) return false;
            if (key == "gain" && value <= 100) gain = value;
            else if (key == "noise" && value <= 100) noise = value;
            else if (key == "mute" && value <= 60000) mute = value;
            else if (key == "period" && value && value <= 60000) period = value;
            else if (key == "seed" && value) seed = value;
            else if (key == "antenna" && value < 4) antenna = value;
            else return false;
        }
        state = seed;
        return mute <= period;
    }
    float jitter(float full) {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return (float(state >> 8) / 8388608.f - 1.f) * (noise * .01f * full);
    }
    void apply(int16_t *iq, size_t count, unsigned per_ms) {
        if (gain == 100 && !noise && !mute) return;
        while (count) {
            const auto phase = index % (uint64_t(period)*per_ms);
            const bool off = phase >= uint64_t(period-mute)*per_ms;
            size_t n = std::min<uint64_t>(count, uint64_t(off ? period : period-mute)*per_ms-phase);
            for (size_t j = 0; j < 2*n; ++j) {
                float x = off ? 0.f : iq[j]*(gain*.01f);
                if (noise) x += jitter(32768.f);
                iq[j] = int16_t(std::clamp(x,-32768.f,32767.f));
            }
            iq += 2*n;
            index += n;
            count -= n;
        }
    }
};
