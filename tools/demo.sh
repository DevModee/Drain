#!/bin/sh
# Creates a made-up profile with projects to try Drain on macOS or Linux without touching anything real.
# Usage: tools/demo.sh /tmp/drain-demo
#        drain --data /tmp/drain-demo/data --home /tmp/drain-demo/home
# The space is really used on the disk: about 1 GB.
set -eu
root=${1:?Say in which new folder to create it.}
if [ -e "$root" ]; then echo "That folder already exists." >&2; exit 1; fi
mkdir -p "$root"
echo "Made-up data for Drain. This folder can be deleted." > "$root/drain-demo.txt"
dev="$root/home/Dev"

# sample PATH MEGABYTES
sample() {
    mkdir -p "$(dirname "$1")"
    if [ "$2" = 0 ]; then echo sample > "$1"; else dd if=/dev/zero of="$1" bs=1048576 count="$2" 2>/dev/null; fi
}

cargo() {
    sample "$1/Cargo.toml" 0
    sample "$1/src/main.rs" 0
    sample "$1/target/.rustc_info.json" 0
    sample "$1/target/CACHEDIR.TAG" 0
    sample "$1/target/debug/.cargo-lock" 0
    sample "$1/target/debug/app" 6
    for i in 1 2 3 4; do sample "$1/target/debug/deps/lib$i-02f1a9c3d4e5b6a7.rlib" "$3"; done
    session="$1/target/debug/incremental/app-02m2kwlge0wf9/s-hpl67be6wl-1e4vx32"
    sample "$session.lock" 0
    sample "$session-3ukhb8d54wsqndhyy0i80fk0r/dep-graph.bin" "$2"
}

next() {
    sample "$1/package.json" 0
    sample "$1/package-lock.json" 0
    sample "$1/next.config.mjs" 0
    sample "$1/.next/BUILD_ID" 0
    sample "$1/.next/cache/webpack/client-development/0.pack.gz" "$2"
    for i in 1 2 3 4 5 6; do
        sample "$1/node_modules/package-$i/package.json" 0
        sample "$1/node_modules/package-$i/index.js" "$3"
    done
    mkdir -p "$1/node_modules/.bin"
    ln -s ../package-1/index.js "$1/node_modules/.bin/package-1"
}

cargo "$dev/atlas" 180 40
cargo "$dev/relay" 60 18
next "$dev/storefront" 50 14
next "$dev/city map" 20 9
sample "$dev/photos/build/summer.jpg" 3
# What the tools share between projects.
sample "$root/home/.gradle/caches/modules-2/files-2.1/library.jar" 25
sample "$root/home/.cache/huggingface/hub/models--demo--small-writer/blobs/weights" 60
mkdir -p "$root/home/.cache/huggingface/hub/models--demo--small-writer/snapshots/1"
ln -s ../../blobs/weights "$root/home/.cache/huggingface/hub/models--demo--small-writer/snapshots/1/model"
# What was written a few minutes ago is not offered.
find "$root/home" -exec touch -h -t 202611140930 {} +
echo "Ready in $root"
