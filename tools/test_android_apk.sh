#!/usr/bin/env bash
set -euo pipefail

apk="${1:?Usage: test_android_apk.sh <signed-apk>}"
package=com.kourosh37.chess
activity="$package/org.qtproject.qt.android.bindings.QtActivity"

adb install -r "$apk"
adb shell am force-stop "$package"
adb shell am start -W -n "$activity"

last_pid=
for ((attempt = 0; attempt < 30; ++attempt)); do
    pid="$(adb shell pidof "$package" | tr -d '\r' || true)"
    if [[ -n "$pid" ]]; then
        last_pid="$pid"
        log="$(adb logcat -d -b main --pid="$pid" -s Chess37:I)"
        if grep -Fq 'Chess Android UI ready' <<< "$log"; then
            sleep 2
            [[ "$(adb shell pidof "$package" | tr -d '\r')" == "$pid" ]]
            echo 'Chess rendered its first frame and stayed running.'
            exit 0
        fi
    fi
    sleep 1
done

if [[ -n "$last_pid" ]]; then
    adb logcat -d -b main -b crash --pid="$last_pid" -t 200
else
    adb logcat -d -b crash -t 100
fi
echo 'The Android startup test did not observe a Chess37 frame.' >&2
exit 1
