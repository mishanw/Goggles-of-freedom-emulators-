set -e; cd "$(dirname "$0")"
sh $HOME/w/musl-arm64.sh -O3 -mcpu=cortex-a55 -mno-outline-atomics -Wall -Wno-misleading-indentation -Wno-format-truncation -s src/hz.c -o out/hz -lm
sh $HOME/w/musl-arm.sh -shared -fPIC -O2 -Wall -Wno-misleading-indentation -s src/shim.c -o out/lib/shim.so
