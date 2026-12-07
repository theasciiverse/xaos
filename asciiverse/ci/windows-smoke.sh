#!/bin/sh
# Windows smoke tests for the staged build (stage/xaos.exe), run in the
# MSYS2 shell of the release workflow; all of them non-interactive.
#   sh asciiverse/ci/windows-smoke.sh
set -eu
root=$(pwd)
exe="$root/stage/xaos.exe"

echo "== DLLs xaos.exe needs (only Windows' own may remain)"
if command -v objdump >/dev/null; then od=objdump; else od=llvm-objdump; fi
dlls=$($od -p "$exe" | sed -n 's/^[[:space:]]*DLL Name: //p')
echo "$dlls"
bad=$(echo "$dlls" | grep -viE '^(api-ms-win-[a-z0-9-]+|kernel32|kernelbase|user32|advapi32|ws2_32|wsock32|secur32|ucrtbase|msvcrt|bcrypt|ntdll|shell32|ole32|gdi32|crypt32)\.dll$' || true)
[ -z "$bad" ] || { echo "not a Windows system DLL: $bad" >&2; exit 1; }

# a folder of its own, away from the install folder, as a user would run it
mkdir -p "$root/smoke" && cd "$root/smoke"

echo "== xaos.exe -help"
timeout 60 "$exe" -help > help.txt
grep -q "Notcurses driver options" help.txt
grep -q "Animation rendering" help.txt
echo "ok: exit 0, with the notcurses driver"

render() { # NAME XAF IMAGETYPE
  rm -f "$1"*.png
  rc=0
  timeout 300 "$exe" -render "$2" -basename "$1" -size 160x120 -renderframerate 2 \
    -renderimage "$3" > "$1.log" 2>&1 || rc=$?
  cat "$1.log"
  [ "$rc" = 0 ] || { echo "render $1 failed: exit $rc" >&2; return 1; }
  n=0
  for f in "$1"*.png; do
    [ -s "$f" ] || { echo "$f is missing or empty" >&2; return 1; }
    [ "$(head -c 4 "$f" | tail -c 3)" = PNG ] || { echo "$f is not a PNG" >&2; return 1; }
    n=$((n + 1))
  done
  [ "$n" -ge 2 ] || { echo "render $1 made $n frames" >&2; return 1; }
  echo "ok: $1, $n frames"
  ls -l "$1"*.png
}

# a zoom from the whole set into Seahorse Valley; the include tests paths
cat > zoom.xaf <<'XAF'
(initstate)
(load "start.xhf")
(morphview -0.745 0.105 0.05 0.05)
(usleep 2000000)
XAF
cat > start.xhf <<'XAF'
(defaultpalette 0)
(formula 'mandel)
(maxiter 200)
(view -0.5 0 3 3)
XAF
echo "== render, 256 colours"
render f zoom.xaf 256
echo "== render, truecolor"
render t zoom.xaf truecolor

echo "== a place, from places/ beside xaos.exe"
render p "$root/stage/places/seahorse.xaf" truecolor

echo "== attractors: a place, and one drifting (the render must end)"
render a "$root/stage/places/ring.xaf" truecolor
render d "$root/stage/places/silk.xaf" 256

echo "== deep zoom: The Deep Dive, past number_t's precision (double on Arm)"
render z "$root/stage/places/deepdive.xaf" 256

echo "== a random example, found beside xaos.exe, three times"
# Load random example inside an animation used to end the animation's own
# replay and crash on what it had freed (src/ui-hlp/play.c, uih_load)
printf '(initstate)\n(loadexample)\n(usleep 500000)\n' > example.xaf
for i in 1 2 3; do
  rc=0
  timeout 120 "$exe" -render example.xaf -basename e -size 160x120 -renderframerate 2 \
    -renderimage 256 > e.log 2>&1 || rc=$?
  cat e.log
  [ "$rc" = 0 ] || { echo "example render failed: exit $rc" >&2; exit 1; }
  ! grep -q "Could not open examples" e.log
  sleep 1
done
echo "ok: examples/ found, no crash"

echo "== started in its own folder (as av does), it saves in the user's folder"
home=$(cygpath -u "$USERPROFILE")
rm -f "$home"/avsmoke*.png
(cd "$root/stage" && timeout 300 "$exe" -render "$(cygpath -m "$root/smoke/zoom.xaf")" \
  -basename avsmoke -size 160x120 -renderframerate 2 -renderimage 256 > /dev/null)
ls -l "$home"/avsmoke*.png
[ -s "$home/avsmoke000000.png" ]
! ls "$root"/stage/avsmoke*.png 2>/dev/null
rm -f "$home"/avsmoke*.png
echo "ok: saved in $USERPROFILE, not in the install folder"
