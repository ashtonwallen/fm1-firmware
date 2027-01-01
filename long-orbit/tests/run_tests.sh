#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Charles Vestal
# LONG ORBIT's tests (from AMB-1's): the written music (tests/host/score_test.c), the instrument
# (tests/host/orbit_test.c: the orbit, the harmony, openings, whole laps of every preset, the mix, the keys), the whole
# app in fm1-base's simulator (tests/scenarios/*.amb: sound, presets, controls, saving, the screen reader), the browser
# build, and the update path (./build.sh first). Four at a time. Screenshots and audio in app/build/scenarios/.
# fm1-base's own tests: base/tests/run_tests.sh.
#   tests/run_tests.sh
set -u
cd "$(dirname "$0")/.."
CC="${CC:-cc}"
PY="${PYTHON:-python3}"
export AC79_SDK="${AC79_SDK:-$HOME/fw-AC79_AIoT_SDK}"   # the package's SDK files, as ./build.sh
B=app/build
OUT=$B/tests
mkdir -p "$OUT" $B/scenarios
rm -f "$OUT"/*.failed
run() {
    name="$1"; shift
    if "$@" > "$OUT/$name.log" 2>&1; then
        echo "  ok   $name"
    else
        : > "$OUT/$name.failed"
        echo "  FAIL $name (see $OUT/$name.log)"
        tail -15 "$OUT/$name.log" | sed 's/^/       /'
    fi
}
run score sh -c "$CC -O1 -Wall -Wextra -Werror -std=c99 -Iapp/dsp -o $OUT/score_test tests/host/score_test.c && $OUT/score_test"
run orbit-build $CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion -Werror -DEN_HOST -Iapp/dsp -Ibase/include \
    -o $OUT/orbit_test tests/host/orbit_test.c app/dsp/orbit.c -lm
run host-build sh build.sh --host
if [ -f $B/longorbit.fwsc ]; then
    run ota-entry sh -c "$CC -w -o $OUT/ota_test base/tests/ota_test.c && $OUT/ota_test $B/longorbit.fwsc"
    run update-loader sh -c "head -c 100000 $B/longorbit.bin > $OUT/old_app.bin && \
        $PY base/tools/fm1pkg_make.py $OUT/old_app.bin $B/loader/ota.bin $OUT/old.fwsc >/dev/null && \
        $CC -w -o $OUT/ldr_test base/tests/ldr_test.c && $OUT/ldr_test $OUT/old.fwsc $B/longorbit.fwsc"
else
    echo "  skip update path (no $B/longorbit.fwsc: ./build.sh)"
fi
if command -v emcc >/dev/null 2>&1; then
    run emu sh -c "sh build.sh --web && node tests/host/emu_test.mjs $B/emu/app.wasm"
else
    echo "  skip emu (no emcc)"
fi
scn() {
    for n in "$@"; do
        mkdir -p "$B/scenarios/$n"
        run "scenario-$n" $B/host/longorbit_host "tests/scenarios/$n.amb" "$B/scenarios/$n"
    done
}
orb() { for n in "$@"; do run "orbit-$n" $OUT/orbit_test $n; done; }
orb harmony &
(run orbit-long-0 $OUT/orbit_test long 0 6; scn first openings persist) &
(run orbit-long-7 $OUT/orbit_test long 7 12; scn controls reader stale) &
(orb pure openings mix play; scn styles long) &
wait
if ls "$OUT"/*.failed >/dev/null 2>&1; then
    echo "TESTS FAILED"
    exit 1
fi
echo "all tests passed"
