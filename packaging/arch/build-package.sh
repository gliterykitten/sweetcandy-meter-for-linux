#!/usr/bin/env bash
# Builds and installs the SweetCandy Arch package from this source tree.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../.." && pwd)"
ver="$(grep -oP '^pkgver=\K.*' "$here/PKGBUILD")"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/bunnymix-$ver"
# Copy the tree without build output.
tar -C "$root" --exclude=./build --exclude=./.git --exclude='./packaging/arch/*.tar.*' \
    --exclude='./packaging/arch/pkg' --exclude='./packaging/arch/src' -cf - . | tar -C "$tmp/bunnymix-$ver" -xf -
tar -C "$tmp" -czf "$here/bunnymix-$ver.tar.gz" "bunnymix-$ver"
cd "$here"
makepkg -sif "$@"
