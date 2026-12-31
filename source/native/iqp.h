// SPDX-License-Identifier: GPL-2.0-only
// Analog IQP1 recordings. See tinkerglass-org/tinkerglass-mod-analog view/iq_pack.h.
#pragma once
#include <array>
#include <cstring>
#include "channel.h"

static int read_iqp(kp::FrontEnd &decoder, Channel &channel) {
    using Sample = std::complex<float>;
    std::array<Sample,256> phase;
    for (int i = 0; i < 256; ++i) phase[i] = std::polar(1024.f, i * (6.28318530718f/256));
    std::vector<uint8_t> buf;
    std::vector<Sample> samples;
    kp::Demodulated output;
    uint64_t lost = 0;
    int tick = 0;
    Sample prev{};
    bool gap = false, started = false;
    uint16_t next = 0;
    while (true) {
        uint8_t h[16];
        size_t got = fread(h,1,16,stdin);
        if (!got) return ferror(stdin) || !started;
        if (got != 16 || memcmp(h,"IQP1",4)) return 2;
        auto word = [&](int i) { return unsigned(h[i]) + 256u*h[i+1]; };
        const unsigned fmt = h[6]&15, n = word(8);
        if (!fmt || fmt > 5 || n > 65520) return 2;
        const unsigned missing = word(12) | (word(14)<<16);
        if (started && next != word(4) && !missing) gap = true;
        next = uint16_t(word(4)+1);
        started = true;
        lost += missing;
        if (!n) continue;
        const unsigned strides[] = {0,1,1,2,8,2};
        unsigned pre = fmt == 3 ? 4 : fmt == 5 ? 16 : 0;
        buf.resize(pre+n*strides[fmt]);
        if (fread(buf.data(),1,buf.size(),stdin) != buf.size()) return 2;
        int ant = channel.antenna;
        if (fmt == 3 && (ant > 1 || (ant && !(buf[2]&1)))) return 3;
        if (fmt != 3 && fmt != 4 && ant) return 3;
        const auto *p = buf.data()+pre;
        samples.clear();
        samples.reserve(n*2);
        if (lost || gap) {
            tick = 0;
            prev = {};
            channel.index += lost;
        }
        std::vector<int16_t> iq(2*n);
        for (unsigned i = 0; i < n; ++i, p += strides[fmt]) {
            Sample z;
            if (fmt == 1 || fmt == 3) z = phase[p[ant]];
            else if (fmt == 2) {
                auto cell = [](int x) { return ((x^8)-8+.5f)*192.f; };
                z = {cell(p[0]>>4), cell(p[0]&15)};
            } else {
                z = {int8_t(p[ant*2])*16.f, int8_t(p[ant*2+1])*16.f};
            }
            iq[2*i] = int16_t(z.real()*16);
            iq[2*i+1] = int16_t(z.imag()*16);
        }
        channel.apply(iq.data(),n,15360);
        // 15.36 -> 20 MS/s, linear interpolation with continuous fractional phase.
        for (unsigned i = 0; i < n; ++i) {
            Sample z(iq[2*i]/16.f, iq[2*i+1]/16.f);
            while (tick < 125) {
                samples.push_back(prev+(z-prev)*(tick/125.f));
                tick += 96;
            }
            tick -= 125;
            prev = z;
        }
        decoder.demod(samples.data(), samples.size(), output, {.lost=(lost*125+48)/96, .gap=gap});
        decoder.decode(output);
        lost = 0;
        gap = false;
    }
}
