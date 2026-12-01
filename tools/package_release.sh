#!/bin/sh
# Build directory must contain the matching v0.1.0 release modules.
set -eu
cd "$(dirname "$0")/.."
build_dir=${1:-build-release}
case "$build_dir" in /*) ;; *) build_dir="$PWD/$build_dir" ;; esac
stage="$build_dir/release-v0.1.0"
mkdir -p "$stage"
cp "$build_dir/displaycalibration.skprx" "$stage/"
cp "$build_dir/displaycalibration.suprx" "$stage/"
cp README.md config-example.txt "$stage/"
cd "$stage"
shasum -a 256 displaycalibration.skprx displaycalibration.suprx README.md config-example.txt > SHA256SUMS.txt
shasum -a 256 -c SHA256SUMS.txt
archive=../VitaDisplayCalibration-v0.1.0.zip
rm -f "$archive"
zip -q -9 "$archive" displaycalibration.skprx displaycalibration.suprx README.md config-example.txt SHA256SUMS.txt
unzip -t "$archive"
shasum -a 256 "$archive"
