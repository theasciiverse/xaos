#!/bin/sh
# Builds XaoS with its terminal drivers as ./xaos: notcurses (the fractal in
# colour, the default) and AAlib on curses (text, -driver aa).
#
# Upstream's configure looks for a system AAlib and wants gettext; here
# everything the program needs is built from source into av-build/ and
# linked in statically, so one script serves every target:
#   - zlib and libpng, for saving images and rendering animations
#   - GSL, whose complex functions the user formula parser (sffe) uses
#   - ncurses 6.5 with terminal descriptions built in (xterm-256color, tmux,
#     screen and others), so it starts even where no terminfo is installed
#   - libunistring and notcurses-core, compiled from its sources with
#     asciiverse/include/notcurses/ in place of its CMake (no multimedia)
#   - AAlib from aalib/ (1.4rc5 with Debian's patches), compiled with only
#     its curses drivers, from asciiverse/include/aalib/config.h
# XaoS itself is compiled the same way, from asciiverse/include/xaos/
# (aconfig.h and version.h in place of configure's), terminal drivers only
# and without gettext (its menus are English; the tutorials keep their own
# translations in catalogs/).
#
#   docker run --rm -v "$PWD":/src -w /src alpine:3.22 sh asciiverse/build.sh
#       Linux: static musl, needs nothing on the system
#   CC_ARCH=arm64 sh asciiverse/build.sh     (or x86_64)
#       macOS, on the runner
#   sh asciiverse/build.sh                   in an MSYS2 UCRT64 or CLANGARM64 shell
#       Windows, as ./xaos.exe: notcurses alone (AAlib's curses driver has
#       no Windows terminal), on MSYS2's static zlib, libpng, GSL, ncurses,
#       libunistring and libiconv (.github/workflows/release.yml installs
#       them); notcurses-core is still ours, built below. Notcurses on
#       Windows reads no terminfo, so ncurses' built-in terminals would add
#       nothing there.
set -eu
ZLIB=1.3.2
LIBPNG=1.6.59
GSL=2.8
GSL_SHA256=6a99eeed15632c6354895b1dd542ed5a855c0f15d9ad1326c6fe2b2c9e423190
NCURSES=6.5
NCURSES_SHA256=136d91bc269a9a5785e5f9e980bc76ab57428f604ce3e5a5a90cebc767971cc6
LIBUNISTRING=1.3
LIBUNISTRING_SHA256=8ea8ccf86c09dd801c8cac19878e804e54f707cf69884371130d20bde68386b7
NOTCURSES=3.0.18
NOTCURSES_COMMIT=9a508f418cd4f45327acb8e2a5fdc4708476f24b
# built into ncurses, for when the system has no terminfo entry for $TERM
FALLBACKS=xterm-256color,xterm,xterm-direct,tmux-256color,tmux,screen-256color,screen,linux,vt100,alacritty,foot,wezterm,vte-256color,konsole-256color,st-256color,ms-terminal
# where ncurses looks for terminfo: Linux distributions, macOS, Homebrew
TERMINFO_DIRS_BUILTIN=/etc/terminfo:/usr/share/terminfo:/lib/terminfo:/usr/lib/terminfo:/usr/local/share/terminfo:/opt/homebrew/share/terminfo

windows=""
case "${MSYSTEM:-}" in UCRT64|MINGW64|CLANG64|CLANGARM64) windows=1 ;; esac

if [ -f /etc/alpine-release ] && [ "$(id -u)" = 0 ]; then
  apk add --no-cache build-base curl git linux-headers >/dev/null
fi

root=$(cd "$(dirname "$0")/.." && pwd)
deps="$root/av-build"
prefix="$deps/prefix"
mkdir -p "$deps" "$prefix/lib" "$prefix/include"
sha256() { if command -v sha256sum >/dev/null; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1; }
# fetch NAME URL SHA256: a GNU tarball, checked, unpacked into av-build/
fetch() {
  [ -d "$deps/$1" ] && return
  curl -sfL -o "$deps/$1.tar.gz" "$2"
  [ "$(sha256 "$deps/$1.tar.gz")" = "$3" ] || { echo "$1.tar.gz: wrong sha256" >&2; exit 1; }
  tar -xzf "$deps/$1.tar.gz" -C "$deps"
}
jobs=$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)
# EXTRA_CFLAGS=-g NOSTRIP=1 for a binary a debugger can read
cflags="-O2${CC_ARCH:+ -arch $CC_ARCH}${EXTRA_CFLAGS:+ $EXTRA_CFLAGS}"
host=""
if [ "$(uname)" = Darwin ]; then
  case "${CC_ARCH:-$(uname -m)}" in
    arm64) host=aarch64-apple-darwin ;;
    *) host=x86_64-apple-darwin ;;
  esac
fi

if [ -z "$windows" ]; then
if [ ! -f "$prefix/lib/libz.a" ]; then
  [ -d "$deps/zlib" ] || git clone -q --depth 1 -b "v$ZLIB" https://github.com/madler/zlib "$deps/zlib"
  (cd "$deps/zlib" && CFLAGS="$cflags" ./configure --static --prefix="$prefix" >/dev/null &&
     make -j "$jobs" >/dev/null && make install >/dev/null)
fi

if [ ! -f "$prefix/lib/libpng.a" ]; then
  [ -d "$deps/libpng" ] || git clone -q --depth 1 -b "v$LIBPNG" https://github.com/pnggroup/libpng "$deps/libpng"
  (cd "$deps/libpng" && CFLAGS="$cflags" CPPFLAGS="-I$prefix/include" LDFLAGS="-L$prefix/lib" \
     ./configure --disable-shared --prefix="$prefix" ${host:+--host=$host} >/dev/null &&
     make -j "$jobs" >/dev/null && make install >/dev/null)
fi

if [ ! -f "$prefix/lib/libgsl.a" ]; then
  fetch "gsl-$GSL" "https://ftp.gnu.org/gnu/gsl/gsl-$GSL.tar.gz" "$GSL_SHA256"
  (cd "$deps/gsl-$GSL" && CFLAGS="$cflags" ./configure --disable-shared --prefix="$prefix" \
     ${host:+--host=$host} >/dev/null && make -j "$jobs" >/dev/null && make install >/dev/null)
fi

# ncurses: first tic and infocmp for this machine, which turn the fallback
# terminal descriptions into C, then the library itself
if [ ! -f "$prefix/lib/libncursesw.a" ]; then
  fetch "ncurses-$NCURSES" "https://ftp.gnu.org/gnu/ncurses/ncurses-$NCURSES.tar.gz" "$NCURSES_SHA256"
  nopts="--without-shared --without-debug --without-cxx --without-cxx-binding --without-ada
    --without-manpages --without-tests --enable-widec --disable-db-install --disable-pc-files"
  mkdir -p "$deps/ncurses-host" "$deps/ncurses-target"
  # shellcheck disable=SC2086
  (cd "$deps/ncurses-host" && "$deps/ncurses-$NCURSES/configure" --prefix="$deps/ncurses-tools" \
     $nopts >/dev/null && make -j "$jobs" >/dev/null && make install >/dev/null)
  # shellcheck disable=SC2086
  (cd "$deps/ncurses-target" && CFLAGS="$cflags" "$deps/ncurses-$NCURSES/configure" \
     --prefix="$prefix" ${host:+--host=$host} $nopts --without-progs --enable-overwrite \
     --with-fallbacks="$FALLBACKS" --with-tic-path="$deps/ncurses-tools/bin/tic" \
     --with-infocmp-path="$deps/ncurses-tools/bin/infocmp" \
     --with-terminfo-dirs="$TERMINFO_DIRS_BUILTIN" --with-default-terminfo-dir=/usr/share/terminfo \
     >/dev/null && make -j "$jobs" >/dev/null && make install >/dev/null)
fi
curses="-lncursesw"

if [ ! -f "$prefix/lib/libunistring.a" ]; then
  fetch "libunistring-$LIBUNISTRING" "https://ftp.gnu.org/gnu/libunistring/libunistring-$LIBUNISTRING.tar.gz" "$LIBUNISTRING_SHA256"
  (cd "$deps/libunistring-$LIBUNISTRING" && CFLAGS="$cflags" ./configure --disable-shared \
     --prefix="$prefix" ${host:+--host=$host} >/dev/null && make -j "$jobs" >/dev/null &&
     make install >/dev/null)
fi
fi

# notcurses-core, from the pinned release plus asciiverse/patches/
nc="$deps/notcurses"
if [ ! -d "$nc" ]; then
  git -c advice.detachedHead=false clone -q --depth 1 -b "v$NOTCURSES" https://github.com/dankamongmen/notcurses "$nc"
  [ "$(git -C "$nc" rev-parse HEAD)" = "$NOTCURSES_COMMIT" ] || { echo "notcurses: wrong commit" >&2; exit 1; }
  for p in "$root"/asciiverse/patches/notcurses-*.patch; do git -C "$nc" apply "$p"; done
fi
if [ ! -f "$prefix/lib/libnotcurses-core.a" ] || [ -n "$(find "$root/asciiverse/include/notcurses" "$root/asciiverse/patches" -newer "$prefix/lib/libnotcurses-core.a" -type f)" ]; then
  rm -rf "$deps/notcurses-obj" && mkdir -p "$deps/notcurses-obj"
  ncdefs=""
  if [ -n "$windows" ]; then
    ncdefs="-DNCURSES_STATIC -I$MINGW_PREFIX/include/ncursesw"
  elif [ "$(uname)" != Darwin ]; then
    ncdefs="-D_XOPEN_SOURCE=700 -D_GNU_SOURCE -D_DEFAULT_SOURCE"
  fi
  for f in "$nc"/src/lib/*.c "$nc"/src/compat/compat.c; do
    # shellcheck disable=SC2086
    cc $cflags -std=gnu2x -w -DNDEBUG $ncdefs -I"$root/asciiverse/include/notcurses" \
      -I"$nc/include" -I"$nc/src" -I"$prefix/include" -c "$f" \
      -o "$deps/notcurses-obj/$(basename "$f" .c).o"
  done
  rm -f "$prefix/lib/libnotcurses-core.a"
  ar rc "$prefix/lib/libnotcurses-core.a" "$deps"/notcurses-obj/*.o
  ranlib "$prefix/lib/libnotcurses-core.a"
fi

# AAlib: the library's sources minus the drivers for X11, S-Lang, GPM, the
# Linux console, DOS and OS/2
if [ -z "$windows" ] && { [ ! -f "$prefix/lib/libaa.a" ] || [ -n "$(find "$root/aalib/src" "$root/asciiverse/include/aalib" -newer "$prefix/lib/libaa.a" -type f)" ]; }; then
  rm -rf "$deps/aalib-obj" && mkdir -p "$deps/aalib-obj"
  for f in aafont aafonts aavyhen aamktabl aamem aaprintf aahelp aafastre fontgl font16 \
           font14 fontx16 fontx13 fontx13b fontcour aarec font9 font8 fontline aacurses \
           aacurkbd aacurmou aalib aaflush aarender aaout aain aaedit aaregist aakbdreg \
           aamoureg aasave aastdout aastdin aaparse aaimgwidth aaimgheight aascrwidth \
           aascrheight aammwidth aammheight aaimage aatext aacurrfnt aaattrs aaputpixel \
           aarecfunc; do
    # shellcheck disable=SC2086
    cc $cflags -w -I"$root/asciiverse/include/aalib" -I"$root/asciiverse/include/compat" \
      -I"$root/aalib/src" -I"$prefix/include" -c "$root/aalib/src/$f.c" -o "$deps/aalib-obj/$f.o"
  done
  rm -f "$prefix/lib/libaa.a"
  ar rc "$prefix/lib/libaa.a" "$deps"/aalib-obj/*.o
  ranlib "$prefix/lib/libaa.a"
  mkdir -p "$prefix/include"
  cp "$root/aalib/src/aalib.h" "$prefix/include/"
fi

cd "$root/src"
srcs="
  engine/formulas.c engine/fractal.c engine/btrace.c engine/palettef.c engine/emboss.c
  engine/star.c engine/anti.c engine/dither.c engine/edge.c engine/edge2.c engine/rotate.c
  engine/zoom.c engine/blur.c engine/interlace.c engine/itersmall.c engine/stereogram.c
  engine/3d.c engine/subwindow.c engine/plane.c engine/julia.c engine/i386.c
  filter/image.c filter/palette.c filter/random.c filter/grlib.c filter/font.c filter/filter.c
  ui/drivers.c ui/ui.c ui/uihelp.c ui/param.c ui/fparams.c ui/filesel.c ui/uimenu.c
  ui/pipecmd.c ui/dialog.c
  ui-hlp/autopilot.c ui-hlp/ui_helper.c ui-hlp/menu.c ui-hlp/play.c ui-hlp/messg.c
  ui-hlp/render.c ui-hlp/playtext.c ui-hlp/save.c ui-hlp/wstack.c
  util/png.c util/catalog.c util/thread.c util/xstring.c util/help.c util/xerror.c
  util/xshl.c util/xldio.c util/xstdio.c util/xmenu.c util/timers.c
  sffe/sffe.c sffe/sffe_cmplx_gsl.c
  ui/ui-drv/nc/ui_nc.c ui/ui-drv/nc/nc_gui.c"
if [ -n "$windows" ]; then
  # notcurses wants Winsock and GetUserNameEx (secur32) on Windows
  exe="$root/xaos.exe"
  libs="-lnotcurses-core -lncursesw -lunistring -liconv -lgsl -lgslcblas -lpng -lz -lm
    -lpthread -lws2_32 -lwsock32 -lsecur32"
  static="-static" defs="-DNCURSES_STATIC"
else
  exe="$root/xaos"
  srcs="$srcs ui/ui-drv/aa/ui_aa.c"
  libs="-laa -lnotcurses-core $curses -lunistring -lgsl -lpng -lz -lm -lpthread"
  static="-static" defs=""
  [ "$(uname)" = Darwin ] && static="" libs="$libs -liconv"
fi
rm -f "$exe"
# shellcheck disable=SC2086
cc $cflags -fomit-frame-pointer -w -DSFFE_USING -DSFFE_CMPLX_GSL $defs \
  -I"$root/asciiverse/include/xaos" -I"$root/asciiverse/include/compat" -Iinclude \
  -I"$prefix/include" -I"$nc/include" $srcs $static -L"$prefix/lib" $libs \
  -o "$exe"
if [ -z "${NOSTRIP:-}" ]; then
  if command -v strip >/dev/null; then strip "$exe"; else llvm-strip "$exe"; fi
fi
echo "built $(basename "$exe")"
