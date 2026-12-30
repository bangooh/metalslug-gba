#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
run_test(){
 name=$1
 shift
 gcc -Isrc -O2 -ffunction-sections -fdata-sections -Wl,--gc-sections "tests/test_$name.c" "$@" -o "$out/$name"
 "$out/$name"
}
run_test autofire
run_test autofire_hud src/session_system.c
run_test autofire_runtime src/native_runtime.c src/source_input.c
run_test recovery src/native_link.c
run_test radio src/native_link.c
run_test sync_codec src/native_snapshot.c
python3 -m unittest discover -s tests
