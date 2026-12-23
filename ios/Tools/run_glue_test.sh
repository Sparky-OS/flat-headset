#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds and runs Tests/ComputersGlueTest.mm, Tests/ViewerSheetsTest.mm and Tests/VolumeWatchGlueTest.mm: the Computers page, the Viewer and Codec sheets and the volume themselves on
# Linux (Tests/ObjCStubs/README.md). Clang, x86-64.
# Usage: run_glue_test.sh BUILD-FOLDER    OPENSSL=PREFIX for an OpenSSL 3 that is not the system's; COMPUTERS=FILE for another Computers.mm
set -euo pipefail
if [[ $(uname -sm) != 'Linux x86_64' ]]; then echo 'This test runs on x86-64 Linux; on macOS use Xcode.' >&2; exit 2; fi
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd); out=${1:?the folder to build in}; mkdir -p "$out"
cxx=("${CLANGXX:-clang++}" -std=c++17 -g -O1); ssl=(); libs=(-lssl -lcrypto)
if [[ -n ${OPENSSL:-} ]]; then ssl=(-I "$OPENSSL/include"); libs=("$OPENSSL/lib/libssl.a" "$OPENSSL/lib/libcrypto.a" -ldl); fi
objc=(-x objective-c++ -fobjc-runtime=gnustep-1.9 -fobjc-arc -fblocks -DFH_OBJC_SYNTAX_ONLY=1 -I "$root/Tests/ObjCStubs" -Wno-incomplete-implementation -Wno-objc-property-implementation)
pids=()
build(){ local name=$1; shift; "${cxx[@]}" "${ssl[@]}" "$@" -c -o "$out/$name.o" & pids+=($!); }
build Computers "${objc[@]}" -Werror "${COMPUTERS:-$root/Sources/Computers.mm}"
for source in Look Root ViewerSettings ViewerSheets VolumeWatch; do build "$source" "${objc[@]}" -Werror "$root/Sources/$source.mm"; done
build ComputersTest "${objc[@]}" "$root/Tests/ComputersGlueTest.mm"
build SheetsTest "${objc[@]}" "$root/Tests/ViewerSheetsTest.mm"
build VolumeTest "${objc[@]}" "$root/Tests/VolumeWatchGlueTest.mm"
build Kit "${objc[@]}" "-DFH_STRINGS=\"$root/Resources/en.lproj/Localizable.strings\"" "$root/Tests/ObjCRun/Kit.mm"
build Runtime "$root/Tests/ObjCRun/Runtime.cpp"
for source in Pairing/Pairing Session/SessionControl Session/SessionLog Session/Frames Session/HeadsetVideo Session/Pose Session/PoseLink Sources/CatchSettings Sources/Pattern Viewer/Viewer Viewer/CustomViewer; do
    build "$(basename "$source")" -w "$root/$source.cpp"
done
for source in lens_distortion distortion_mesh polynomial_radial_distortion util/matrix_4x4 qrcode/cardboard_v1/cardboard_v1; do
    build "$(basename "$source")" -w -I "$root/ThirdParty/Cardboard" "$root/ThirdParty/Cardboard/$source.cc"
done
for pid in "${pids[@]}"; do wait "$pid"; done
link(){ local name=$1 with=() object; shift; for object in "$@"; do with+=("$out/$object.o"); done; "${cxx[@]}" -o "$out/$name" "${with[@]}" "${libs[@]}" -lpthread; }
engine=(Kit Runtime Look Pairing SessionControl SessionLog Frames HeadsetVideo Pose PoseLink CatchSettings Pattern)
link computers-glue-test ComputersTest Computers Root "${engine[@]}"
link viewer-sheets-test SheetsTest ViewerSheets ViewerSettings Viewer CustomViewer lens_distortion distortion_mesh polynomial_radial_distortion matrix_4x4 cardboard_v1 "${engine[@]}"
link volume-glue-test VolumeTest VolumeWatch "${engine[@]}"
status=0; for test in computers-glue-test viewer-sheets-test volume-glue-test; do "$out/$test" || status=$?; done
exit "$status"
