# sh make-avatar.sh KOOKA-CORE FOLDER: the made-up signal, with the mod's own `make`. 65 bursts and, as its first frame says, 538 lost samples: then its end fits its beginning.
cd "$2" || exit 1; "$1" make a.new -m 6 -s 30 -f 501 -n 66 -r 4 -V /system/etc/g3/radio/avatar-tree.hevc || exit 1
tail -c +32753 a.new | head -c 18865152 >a.cut && rm -f a.new && printf '\032\002' | dd of=a.cut bs=1 seek=12 conv=notrunc 2>/dev/null && mv a.cut avatar-tree.iqp
