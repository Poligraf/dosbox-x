#!/bin/sh
# Cross build of DOSBox-X for the Pandory DX (Linaro GCC 6.3.1, SDL 2.0.7 headers, the device's own libSDL2).
# Usage:  PDX=/path/to/pandorydx-toolchain SDLINC=/path/to/SDL-release-2.0.7/include sh ports/pandory/build.sh [out dir]
# Needs on the PC: autoconf automake libtool make (and nasm/qemu-user only for the tests).
# Result: <out>/dosbox-x (unstripped) and <out>/dosbox-x.stripped
set -e
SRC=$(cd "$(dirname "$0")/../.." && pwd)
PDX=${PDX:?set PDX to the pandorydx-toolchain checkout}
SDLINC=${SDLINC:?set SDLINC to the SDL 2.0.7 include folder}
OUT=${1:-/tmp/dosbox-x-pandory-build}
TC=$PDX/existing_toolchain_gcc_6.3.1_linaro
T=$TC/bin/arm-linux-gnueabihf
DEVLIBS=$PDX/libraries_from_pandoradx
PFX=$OUT/deps/prefix
OPT="-mcpu=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=hard"
export PATH=$OUT/bin:$TC/bin:$PATH
mkdir -p "$OUT/bin" "$OUT/deps" "$PFX"

# sdl2-config for configure: SDL 2.0.7 headers, the device's own library
cat > "$OUT/bin/sdl2-config" <<EOS
#!/bin/sh
case "\$1" in
 --version) echo 2.0.7;;
 --cflags) echo "-I$SDLINC -D_REENTRANT";;
 --libs|--static-libs) echo "$DEVLIBS/libSDL2-2.0.so.0 -lpthread";;
 *) exit 1;;
esac
EOS
chmod +x "$OUT/bin/sdl2-config"

# static zlib and libpng from the copies in vs/ (the sysroot has no headers for them)
if [ ! -f "$PFX/lib/libpng.a" ]; then
  rm -rf "$OUT/deps/zlib" "$OUT/deps/libpng"
  cp -r "$SRC/vs/zlib" "$OUT/deps/zlib"; cp -r "$SRC/vs/libpng" "$OUT/deps/libpng"
  (cd "$OUT/deps/zlib" && CC=$T-gcc AR=$T-ar RANLIB=$T-ranlib CFLAGS="$OPT -O3" ./configure --static --prefix="$PFX" && make && make install)
  (cd "$OUT/deps/libpng" && CC=$T-gcc AR=$T-ar RANLIB=$T-ranlib CFLAGS="$OPT -O3 -I$PFX/include" CPPFLAGS="-I$PFX/include" \
     LDFLAGS="-L$PFX/lib" ./configure --host=arm-linux-gnueabihf --build="$(uname -m)-pc-linux-gnu" --prefix="$PFX" --disable-shared --enable-static --enable-arm-neon=no \
     && make && make install)
fi

# autogen writes into the tree: work in a copy
rm -rf "$OUT/dbx"; mkdir -p "$OUT/dbx"
(cd "$SRC" && tar cf - --exclude=./build --exclude=./.git .) | (cd "$OUT/dbx" && tar xf -)
cd "$OUT/dbx"
sh autogen.sh

# --host must say armv7l: with "arm-linux-gnueabihf" configure picks the 64-bit ARM dynamic core (configure.ac, host_cpu=arm).
# configure removes every -O flag from CFLAGS/CXXFLAGS, so -O3 goes in with --disable-optimize and CPPFLAGS.
export CC="$T-gcc" CXX="$T-g++" AR="$T-ar" RANLIB="$T-ranlib" STRIP="$T-strip" LD="$T-ld" NM="$T-nm" OBJDUMP="$T-objdump"
export CFLAGS="$OPT -DPANDORY_DX=1" CXXFLAGS="$OPT -DPANDORY_DX=1" CPPFLAGS="-O3 -I$PFX/include"
export LIBS="-lm -ldl"
export LDFLAGS="-L$PFX/lib -L$DEVLIBS -Wl,-rpath-link,$DEVLIBS -Wl,--allow-shlib-undefined"
export SDL2_CONFIG="$OUT/bin/sdl2-config" PKG_CONFIG_LIBDIR=/nonexistent
./configure --host=armv7l-unknown-linux-gnueabihf --build="$(uname -m)-pc-linux-gnu" \
  --enable-sdl2 --disable-opengl --disable-x11 --disable-sdlnet --disable-freetype --disable-printer \
  --disable-libslirp --disable-libfluidsynth --disable-alsa-midi --disable-debug --disable-avcodec \
  --disable-gamelink --disable-dosbox_agent --disable-optimize
grep -q "define C_TARGETCPU ARMV7LE" config.h || { echo "ERROR: wrong dynamic core selected"; exit 1; }
make -j"${JOBS:-1}"
cp src/dosbox-x "$OUT/dosbox-x"
$T-strip -o "$OUT/dosbox-x.stripped" "$OUT/dosbox-x"
ls -l "$OUT/dosbox-x" "$OUT/dosbox-x.stripped"
