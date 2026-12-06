#!/bin/sh
# Lays out the av archive in stage/: the start script at the top, XaoS in
# lib/ with the data it looks for beside itself (help/, tutorial/,
# places/, catalogs/ and examples/, the examples in one folder as upstream's
# `make install` puts them), the licences beside them.
# On Windows (after build.sh made xaos.exe) there is no start script: av
# starts xaos.exe at the top, and the data sits beside it, where XaoS
# finds it by asking Windows where the .exe is (src/util/xstdio.c).
set -eu
if [ -f xaos.exe ]; then
  data=stage
  rm -rf stage && mkdir -p stage
  cp xaos.exe stage/
else
  data=stage/lib
  rm -rf stage && mkdir -p stage/lib
  cp asciiverse/xaos stage/xaos
  cp xaos stage/lib/xaos
fi
mkdir -p "$data/help" "$data/tutorial" "$data/places" "$data/catalogs" "$data/examples"
cp help/xaos.hlp "$data/help/"
cp tutorial/*.xaf tutorial/*.xhf "$data/tutorial/"
cp places/*.xaf "$data/places/"
cp catalogs/*.cat "$data/catalogs/"
cp examples/*/*.xaf examples/*/*.xpf examples/README "$data/examples/"
cp COPYING README.md PATCHES.md stage/
# notcurses has only its COPYRIGHT notice; Apache-2.0 wants the licence too
cat av-build/notcurses/COPYRIGHT - asciiverse/Apache-2.0.txt > stage/COPYING.notcurses <<'EOT'

The Apache License, Version 2.0, follows.

EOT
if [ -f xaos.exe ]; then
  # MSYS2's ncurses, as linked in; its licence as MSYS2 ships it
  for f in "$MINGW_PREFIX"/share/licenses/ncurses/*; do
    [ -f "$f" ] && cp "$f" stage/COPYING.ncurses && break
  done
else
  cp av-build/ncurses-*/COPYING stage/COPYING.ncurses
fi
