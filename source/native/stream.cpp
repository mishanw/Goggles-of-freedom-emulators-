// SPDX-License-Identifier: GPL-2.0-only
#include <thread>
#include <mutex>
#include <memory>
#include <atomic>
#include <unistd.h>
#include "keep.h"
#include "play.h"
#include "receiver.inc"
}
int main(int argc, char **argv) {
    bool framed = argc == 2 && !strcmp(argv[1], "--framed");
    avrx::Tables tables;
    auto rx = std::make_unique<live::Receiver>(tables, 3,
        [framed](const auto &frame, bool, uint64_t) {
            uint32_t n = frame.size();
            if (framed) fwrite(&n, sizeof n, 1, stdout);
            fwrite(frame.data(), 1, frame.size(), stdout);
            fflush(stdout);
        });
    uint8_t header[16], data[98304];
    while (fread(header, 1, 16, stdin) == 16) {
        unsigned n = header[8] + 256u * header[9];
        if (memcmp(header, "IQP1", 4) || header[6] != 9 || !n || n % 2) return 2;
        if (fread(data, 3, n / 2, stdin) != n / 2 || !rx->frame(header, data)) return 2;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(150));
}
