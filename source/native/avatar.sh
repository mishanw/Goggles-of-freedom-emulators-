#!/bin/sh
set -eu
K=${1:-native/deps/kooka}
revision=$(cat "$K/revision" 2>/dev/null || git -C "$K" rev-parse HEAD) || exit 1
if [ "$revision" != c9c5c5159b4a4b3cd9704863fe80de91da77d97b ]; then
    echo "Expected Kookaburra c9c5c51. See native/README.md" >&2
    exit 1
fi
# keep.h uses std::min with a list, but does not include <algorithm> itself. GCC on Linux needs it.
set -- -include algorithm
case "$(uname -m)" in x86_64|amd64) set -- "$@" -msse4.1 ;; esac
# Retain the offline make/decode commands only. Linux joystick and Wi-Fi
# headers are not portable to Darwin. Input pinned to Kookaburra c9c5c51.
sed -n '1,13p;15,18p;23,162p;178,190p;253p' "$K/src/main.cpp" > "$PWD/native/offline.cpp"
echo 'return 2; }' >> native/offline.cpp
# Honor an explicit kHz offset in offline decode, retaining auto-tune if omitted.
sed 's/const double off = tuning(T, x, threads); off != 0/const double correction = off ? off : tuning(T, x, threads); correction != 0/; /const double correction =/s/-off \/ 1e3/-correction \/ 1e3/; /const double correction =/s/x.size(), off/x.size(), correction/' native/offline.cpp > native/host.cpp
c++ "$@" -std=c++20 -O3 -ffast-math -I"$K/src" native/host.cpp -o native/kooka-core -lpthread
# Build only the streaming receiver, without the radio and menu services.
sed -n '1,11p;13p;21,22p;24p;27,184p' "$K/src/live.h" |
 sed 's/ | MAP_POPULATE//g; /pthread_setname_np/d; /#ifndef _WIN32/d; /Ring() {/c\
  Ring() { const size_t B = SIZE / 2 * 3; FILE *tmp = tmpfile(); if (!tmp) throw std::runtime_error("ring"); int fd = dup(fileno(tmp)); fclose(tmp); if (fd < 0 || ftruncate(fd, B + 4096)) throw std::runtime_error("ring size");
' > native/receiver.inc
c++ "$@" -std=c++20 -O3 -ffast-math -I"$K/src" native/stream.cpp -o native/avatar-rx -lpthread
