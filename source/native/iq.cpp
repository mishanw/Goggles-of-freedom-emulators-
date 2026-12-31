// SPDX-License-Identifier: GPL-2.0-only
// Centered 40 MS/s CS16 input, little-endian width/height and RGB24 output.
#include <fpvdroid/analog.h>
#include <fpvdroid/hdzero.h>
#include "iqp.h"
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <complex>
#include <string_view>
#include <vector>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static void picture(const uint8_t *pixels, int w, int h) {
    const uint32_t dimensions[] = {uint32_t(w), uint32_t(h)};
    static std::vector<uint8_t> rgb;
    rgb.resize(size_t(w) * h * 3);
    for (size_t i = 0; i < rgb.size(); i += 3, pixels += 4) {
        rgb[i] = pixels[0];
        rgb[i+1] = pixels[1];
        rgb[i+2] = pixels[2];
    }
    if (fwrite(dimensions, sizeof dimensions, 1, stdout) != 1 ||
        fwrite(rgb.data(), 1, rgb.size(), stdout) != rgb.size() || fflush(stdout))
        std::exit(1);
}

int main(int argc, char **argv) {
    static_assert(std::endian::native == std::endian::little);
    Channel channel;
    if (argc < 2 || !channel.configure(argc, argv)) return 2;
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    constexpr size_t block = 32768;
    std::vector<int16_t> iq(block * 2);
    auto read = [&] {
        size_t n = fread(iq.data(), 4, block, stdin);
        channel.apply(iq.data(), n, 40000);
        return n;
    };
    std::string_view kind(argv[1]);
    if (kind == "analog" || kind == "iqp") {
        std::vector<std::complex<float>> samples(block);
        kp::FrontEnd decoder(kind == "iqp" ? 20e6 : 40e6, 0, [](const kp::Frame &f) {
            picture(f.data, f.width, f.height);
        }, {}, {.comb = true});
        if (kind == "iqp") return read_iqp(decoder, channel);
        while (size_t n = read()) {
            for (size_t i = 0; i < n; i++)
                samples[i] = {iq[2*i] / 16.f, iq[2*i+1] / 16.f};
            decoder.feed(samples.data(), n);
        }
    } else if (kind == "hdzero" || kind == "hdzero-narrow") {
        hdz::Decoder decoder({.band = kind == "hdzero" ? hdz::Band::Wide : hdz::Band::Narrow});
        while (size_t n = read())
            decoder.push(iq.data(), n, [](const uint8_t *p, const hdz::Mode &m) {
                picture(p, m.w, m.h);
            });
    } else return 2;
    return ferror(stdin);
}
