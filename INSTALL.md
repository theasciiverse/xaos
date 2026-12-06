Building XaoS
=============

This is the terminal-only XaoS maintained by Asciiverse. To play it, install
it with av, or take a release archive or the .deb, .rpm or Arch package from
https://github.com/theasciiverse/xaos-terminal/releases.

To build it from source, one script builds everything it needs and links it
statically into `./xaos`:

```
docker run --rm -v "$PWD":/src -w /src alpine:3.22 sh asciiverse/build.sh   # Linux
CC_ARCH=arm64 sh asciiverse/build.sh                                       # macOS (or x86_64)
```

Then `sh asciiverse/stage.sh` lays out the program with its help, tutorials
and examples in `stage/`. See PATCHES.md for what is built and how.
