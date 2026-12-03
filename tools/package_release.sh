#!/bin/sh
# Build directory must contain the three matching v0.2.1 modules.
set -eu
cd "$(dirname "$0")/.."
build_dir=${1:-build-v0.2.1}
qmr_dir=${2:-.refs/qmr-v2.5}
case "$build_dir" in /*) ;; *) build_dir="$PWD/$build_dir" ;; esac
case "$qmr_dir" in /*) ;; *) qmr_dir="$PWD/$qmr_dir" ;; esac
stage=$(mktemp -d "$build_dir/release-v0.2.1.XXXXXX")
trap 'rm -rf "$stage"' EXIT HUP INT TERM
# Pin the official unmodified framework and resource used on the test device.
(cd "$qmr_dir" && printf '%s\n' \
 '7b1fdd0c97a8e8c848f1dc186f15d28b1704242bd68db5028888d75b0fdc2a78  QuickMenuReborn.suprx' \
 '0e1c2ac10fc8fd6d9c6b9b60ea690f5b03bf038b3e74dcb9358a4ebca02aae61  qmr_plugin.rco' | shasum -a 256 -c -)
cp "$build_dir/displaycalibration-auto.skprx" "$stage/"
cp "$build_dir/displaycalibration-auto.suprx" "$stage/"
cp README.md CHANGELOG.md config-example.txt "$stage/"
mkdir -p "$stage/QuickMenuReborn"
cp "$build_dir/displaycalibration-quickmenu.suprx" "$stage/QuickMenuReborn/"
cp "$qmr_dir/QuickMenuReborn.suprx" "$qmr_dir/qmr_plugin.rco" "$stage/QuickMenuReborn/"
cp third_party/QuickMenuReborn/LICENSE "$stage/QuickMenuReborn/LICENSE.txt"
cp third_party/QuickMenuReborn/README.md "$stage/QuickMenuReborn/UPSTREAM.md"
cd "$stage"
find . -type f ! -name SHA256SUMS.txt | LC_ALL=C sort | while IFS= read -r p; do shasum -a 256 "${p#./}"; done > SHA256SUMS.txt
shasum -a 256 -c SHA256SUMS.txt
archive="$build_dir/VitaDisplayCalibration-v0.2.1.zip"
rm -f "$archive"
zip -q -9 -r "$archive" .
unzip -t "$archive"
shasum -a 256 "$archive"
