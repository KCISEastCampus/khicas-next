#!/usr/bin/env bash
set -euo pipefail

: "${TOOLS_DIR:?Set TOOLS_DIR to the SDK installation directory}"
: "${DOWNLOAD_DIR:?Set DOWNLOAD_DIR to the SDK download cache}"
mkdir -p "$TOOLS_DIR/bin" "$TOOLS_DIR/runtime" "$DOWNLOAD_DIR"

fetch_verified() {
    local url=$1 digest=$2 file=$3
    if [[ ! -f "$file" ]]; then
        curl --fail --location --retry 3 --retry-delay 3 --connect-timeout 30 \
            --max-time 300 --output "$file.part" "$url"
        printf '%s  %s\n' "$digest" "$file.part" | sha256sum --check --status
        mv -f -- "$file.part" "$file"
    fi
    printf '%s  %s\n' "$digest" "$file" | sha256sum --check
}

upstream='https://www-fourier.univ-grenoble-alpes.fr/~parisse/casio'
mkg3a_commit=502381ee402d8435126be3ac651ad9b42db26d33
fetch_verified "$upstream/casiolocal.tgz" \
    4f58af04b5244b277b1b436d0c02dff5c3d8ac58784987431a25ca72f22a166c "$DOWNLOAD_DIR/casiolocal.tgz"
fetch_verified "$upstream/libmpfr.so.4" \
    50997740cd2446f7f0ee0f4abbde81cd3f9c040dc895120876dcf30b0ef2d278 "$DOWNLOAD_DIR/libmpfr.so.4"
fetch_verified "https://codeload.github.com/tari/mkg3a/tar.gz/$mkg3a_commit" \
    c457513247f1f8b4e1b6c085362632cd40385b6bc3f1c6f6f9d557f569652e48 "$DOWNLOAD_DIR/mkg3a.tar.gz"

tar --extract --gzip --no-same-owner --file "$DOWNLOAD_DIR/casiolocal.tgz" --directory "$TOOLS_DIR"
install -m 644 "$DOWNLOAD_DIR/libmpfr.so.4" "$TOOLS_DIR/runtime/libmpfr.so.4"

scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
tar --extract --gzip --file "$DOWNLOAD_DIR/mkg3a.tar.gz" --directory "$scratch"
source_dir="$scratch/mkg3a-$mkg3a_commit/src"
# Use the upstream Linux configuration for PNG icons. Compile just the packager.
sed -e 's/@mkg3a_VERSION_TAG@/0.5.1/' -e 's/@IS_BIG_ENDIAN@/0/' \
    -e 's/#cmakedefine HAVE_UNISTD_H/#define HAVE_UNISTD_H 1/' \
    -e 's/@USE_PNG@/1/' "$source_dir/config.h.in" > "$source_dir/config.h"
cc -O2 "$source_dir/mkg3a.c" "$source_dir/g3a.c" "$source_dir/images.c" "$source_dir/util.c" \
    -lpng -lz -o "$TOOLS_DIR/bin/mkg3a"

LD_LIBRARY_PATH="$TOOLS_DIR/runtime${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
    "$TOOLS_DIR/opt/sh3eb-elf/bin/sh3eb-elf-g++" --version
"$TOOLS_DIR/bin/mkg3a" -v
