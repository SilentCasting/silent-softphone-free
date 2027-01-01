#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Ihor Martseniuk and Silent Softphone Free contributors
# SPDX-License-Identifier: GPL-3.0-or-later
# Runs the app's own checks (--sip-check and --smoke-test) on Android.
#
#   tests/android_test.sh <debug.apk> [screenshot-dir]
#
# Uses the phone or emulator that adb is connected to, or else starts an emulator. That
# needs KVM and, in ANDROID_SDK_ROOT, the packages "emulator" and $IMAGE. The APK must be a
# debug build: only those take arguments, through intent extras that Qt reads. An installed
# copy of the app is removed first, with its settings.
set -euo pipefail

APK="${1:?usage: android_test.sh <debug.apk> [screenshot-dir]}"
SCREENSHOTS="${2:-}"
# Plain Android: Google's services keep a small machine busy for minutes after the first start.
IMAGE="system-images;android-36;default;x86_64"
PACKAGE="io.github.silentcasting.silentsoftphonefree"
FILES="/data/data/$PACKAGE/files"
PATH="$ANDROID_SDK_ROOT/platform-tools:$ANDROID_SDK_ROOT/emulator:$ANDROID_SDK_ROOT/cmdline-tools/latest/bin:$PATH"

EMULATOR_PID=""
cleanup() { if [ -n "$EMULATOR_PID" ]; then kill "$EMULATOR_PID" 2>/dev/null || true; fi; }
trap cleanup EXIT

wait_for_boot() {
    local deadline=$((SECONDS + 420))
    until [ "$(adb shell getprop sys.boot_completed 2>/dev/null | tr -d '\r')" = 1 ]; do
        if [ $SECONDS -gt $deadline ]; then echo "Android did not start in time" >&2; return 1; fi
        if ! kill -0 "$EMULATOR_PID" 2>/dev/null; then echo "the emulator stopped" >&2; return 1; fi
        sleep 2
    done
}

adb start-server
if ! adb get-state >/dev/null 2>&1; then
    export ANDROID_AVD_HOME="${ANDROID_AVD_HOME:-$(mktemp -d)}"
    log="$ANDROID_AVD_HOME/emulator.log"
    echo no | avdmanager create avd --force -n test -k "$IMAGE" -d pixel_7 >/dev/null
    emulator -avd test -cores 4 -memory 3072 -no-window -no-audio -no-boot-anim -no-snapshot \
        -gpu swiftshader_indirect > "$log" 2>&1 &
    EMULATOR_PID=$!
    wait_for_boot || { tail -n 40 "$log"; exit 1; }
    echo "Android started after ${SECONDS} s"
    sleep 10 # the system is still busy with its first start
fi

adb uninstall "$PACKAGE" >/dev/null 2>&1 || true
for attempt in 1 2 3; do
    adb install -g "$APK" && break # -g: with the microphone and notification permissions
    if [ $attempt = 3 ]; then exit 1; fi
    sleep 15
done
adb logcat -b crash -c

# run <name> <seconds> <arguments>: starts the app and prints what it wrote until it quit.
run() {
    local name="$1" timeout="$2" arguments="$3 --output $FILES/$1.txt"
    echo "=== $name"
    # The emulator's OpenGL draws some shapes wrong, its Vulkan doesn't.
    adb shell am start -W -n "$PACKAGE/.PhoneActivity" \
        --es extraappparams "$(printf %s "$arguments" | base64 -w0)" \
        --es extraenvvars "$(printf %s QSG_RHI_BACKEND=vulkan | base64 -w0)" >/dev/null
    local deadline=$((SECONDS + timeout))
    while adb shell pidof "$PACKAGE" >/dev/null; do
        if [ $SECONDS -gt $deadline ]; then echo "$name did not finish in $timeout s"; break; fi
        sleep 1
    done
    adb shell run-as "$PACKAGE" cat "files/$name.txt" | tr -d '\r' | tee "$RESULTS/$name.txt" \
        || echo "$name wrote nothing"
}

RESULTS="$(mktemp -d)"
run sip-check 120 "--sip-check"
run smoke-test 180 "--smoke-test --screenshots $FILES/screenshots"

if [ -n "$SCREENSHOTS" ]; then
    mkdir -p "$SCREENSHOTS"
    for file in $(adb shell run-as "$PACKAGE" ls files/screenshots | tr -d '\r'); do
        adb exec-out run-as "$PACKAGE" cat "files/screenshots/$file" > "$SCREENSHOTS/$file"
    done
fi

failed=0
grep -q '^TLS and SRTP: ok$' "$RESULTS/sip-check.txt" || { echo "FAILED: SIP check"; failed=1; }
grep -q '^smoke test finished: ' "$RESULTS/smoke-test.txt" || { echo "FAILED: smoke test"; failed=1; }
adb logcat -b crash -d -v brief > "$RESULTS/crash.txt"
if grep -q "$PACKAGE" "$RESULTS/crash.txt" || grep -q 'Fatal signal.*softphonefree' "$RESULTS/crash.txt"; then
    echo "FAILED: the app crashed"
    cat "$RESULTS/crash.txt"
    failed=1
fi
[ $failed = 0 ] && echo "all Android checks passed"
exit $failed
