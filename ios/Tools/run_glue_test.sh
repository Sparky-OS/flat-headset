#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds and runs Tests/ComputersGlueTest.mm: Sources/Computers.mm itself on Linux (Tests/ObjCStubs/README.md). Clang, x86-64.
# Usage: run_glue_test.sh BUILD-FOLDER    OPENSSL=PREFIX for an OpenSSL 3 that is not the system's; COMPUTERS=FILE for another Computers.mm
set -euo pipefail
if [[ $(uname -sm) != 'Linux x86_64' ]]; then echo 'This test runs on x86-64 Linux; on macOS use Xcode.' >&2; exit 2; fi
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd); out=${1:?the folder to build in}; mkdir -p "$out"
cxx=("${CLANGXX:-clang++}" -std=c++17 -g -O1); ssl=(); libs=(-lssl -lcrypto)
if [[ -n ${OPENSSL:-} ]]; then ssl=(-I "$OPENSSL/include"); libs=("$OPENSSL/lib/libssl.a" "$OPENSSL/lib/libcrypto.a" -ldl); fi
objc=(-x objective-c++ -fobjc-runtime=gnustep-1.9 -fobjc-arc -fblocks -DFH_OBJC_SYNTAX_ONLY=1 -I "$root/Tests/ObjCStubs" -Wno-incomplete-implementation -Wno-objc-property-implementation)
pids=(); objects=()
build(){ local name=$1; shift; objects+=("$out/$name.o"); "${cxx[@]}" "${ssl[@]}" "$@" -c -o "$out/$name.o" & pids+=($!); }
build Computers "${objc[@]}" -Werror "${COMPUTERS:-$root/Sources/Computers.mm}"
build Look "${objc[@]}" -Werror "$root/Sources/Look.mm"
build Root "${objc[@]}" -Werror "$root/Sources/Root.mm"
build Test "${objc[@]}" "$root/Tests/ComputersGlueTest.mm"
build Kit "${objc[@]}" "-DFH_STRINGS=\"$root/Resources/en.lproj/Localizable.strings\"" "$root/Tests/ObjCRun/Kit.mm"
build Runtime "$root/Tests/ObjCRun/Runtime.cpp"
for source in Pairing/Pairing Session/SessionControl Session/SessionLog Session/Frames Session/HeadsetVideo Session/Pose Session/PoseLink Sources/CatchSettings Sources/Pattern; do
    build "$(basename "$source")" -w "$root/$source.cpp"
done
for pid in "${pids[@]}"; do wait "$pid"; done
"${cxx[@]}" -o "$out/computers-glue-test" "${objects[@]}" "${libs[@]}" -lpthread
"$out/computers-glue-test"
