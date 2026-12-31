#!/bin/sh
# sh pack.sh hdzero|ascent UPDATE : makes the Windows and the Linux zip into out
set -e; cd "$(dirname "$0")"; B=$1; U=$2; O=${OUT:-out}; E=$(cd .. && pwd); Z=$(mktemp -d); [ $B = hdzero ] && { N="HDZero Goggles Emulator"; MS="goggle goggle2 boxpro"; } || { N="Ascent Goggles Emulator"; MS=ascent; }
S=$(echo "$N" | tr 'A-Z ' 'a-z-'); C=$Z/common; mkdir -p $C/emulator/parts $C/licenses $C/source/src $C/sd-card
xz -T2 -9 -k -c $E/out/sd.img > $C/emulator/parts/sd.img.xz
for m in $MS; do mkdir -p $C/emulator/parts/$m; xz -T1 -9 -k -c $E/out/$m/app.img > $C/emulator/parts/$m/app.img.xz & xz -9 -k -c $E/out/$m/base.cpio > $C/emulator/parts/$m/base.cpio.xz; done; wait
cp $E/emu.py $E/live.py $E/cpio.py run.py disks.py $C/emulator/; echo $U > $C/emulator/UPDATE
echo "This folder is the goggles' SD card. Put files here before you start the emulator." > $C/sd-card/put-files-here.txt
cp $E/src/hw.h $E/src/hz.c $E/src/font.h $E/src/gfx.h $C/source/src/; cp $E/src/start-$B.sh $E/build.sh $E/mkroot.sh $C/source/
if [ $B = hdzero ]; then cp $E/src/shim.c $E/src/libmedia_mpp.c $E/src/libmpp_vo.c $E/src/libcdx_base.c $C/source/src/; cp $HOME/w/hdzero-goggle/LICENSE $C/licenses/HDZERO.txt
else tar cJf $C/source/kestrel-gnd.tar.xz --exclude=.git --exclude=__pycache__ --owner=0 --group=0 --transform 's|^kg|kestrel-gnd|' -C $HOME/w/asc kg; mkdir $C/source/ar_libre-arlink; cp $HOME/w/ar_libre/lib/arlink.c $HOME/w/ar_libre/lib/arlink.h $HOME/w/ar_libre/lib/*.inc $C/source/ar_libre-arlink/; cp $HOME/w/ar_libre/LICENSE $C/licenses/GPL-2.0.txt; cp $HOME/w/kestrel-gnd/LICENSE $C/licenses/GPL-3.0.txt; cp $HOME/w/asc/OFL.txt $C/licenses/CHAKRA-PETCH.txt; cp t/HOW-TO-BUILD.txt $C/source/; fi
cp ../../LICENSE-MIT.txt $C/licenses/MIT.txt; cp ../../FONT-LICENSE.txt $C/licenses/FONT.txt; sed -e "/@THEIRS@/{r t/$B.txt" -e 'd}' t/LICENSES.txt > $C/licenses/LICENSES.txt
sed -i 's|$HOME/w|../..|g' $C/source/*.sh
crlf() { sed 's/\r*$/\r/' "$1"; }
L=$Z/l/$S-linux; W=$Z/w/$S-windows; mkdir -p $Z/l $Z/w; cp -r $C $L; cp -r $C $W
if [ $B = hdzero ]; then lin='In this folder: sh start.sh goggle     or: sh start.sh goggle2     or: sh start.sh boxpro'; win='Unpack the zip, then double-click one of the START files.'; else lin='In this folder: sh start.sh'; win='Unpack the zip, then double-click START.'; fi
[ $B = hdzero ] && MO='goggle|goggle2|boxpro' || MO=; sed "s/@U@/$U/;s#@START@#$lin#" t/README-$B.txt > $L/README.txt; sed "s/@U@/$U/;s#@START@#$win#" t/README-$B.txt | crlf - > $W/README.txt
cp t/settings-$B.txt $L/settings.txt; crlf t/settings-$B.txt > $W/settings.txt; sed "s/ @MODELS@/ $MO/" start.sh > $L/start.sh; sed "s/@U@/$U/" run.bat | crlf - > $W/emulator/run.bat
bat() { printf '@call "%%~dp0emulator\\run.bat" %s\r\n' $2 > "$W/$1.bat"; }
if [ $B = hdzero ]; then bat "START HDZero Goggle" goggle; bat "START HDZero Goggle 2" goggle2; bat "START HDZero BoxPro" boxpro; else bat START ascent; fi
mkdir -p "$O"; for k in Linux:l Windows:w; do F="$O/$N - ${k%:*} - Update $U.zip"; [ ! -e "$F" ] || { echo "exists: $F"; exit 1; }; (cd $Z/${k#*:}; zip -q -X -r $Z/x.zip *); cp $Z/x.zip "$F"; rm $Z/x.zip; ls -l "$F"; done; rm -rf $Z
