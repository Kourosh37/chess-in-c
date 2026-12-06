#!/usr/bin/env bash
set -euo pipefail

apk="${1:?Usage: test_android_apk.sh <signed-apk>}"
package=com.kourosh37.chess
activity="$package/org.qtproject.qt.android.bindings.QtActivity"

adb install -r "$apk"
adb shell am force-stop "$package"
adb shell am start -W -n "$activity"

last_pid=
for ((attempt = 0; attempt < 60; ++attempt)); do
    pid="$(adb shell pidof "$package" | tr -d '\r' || true)"
    if [[ -n "$pid" ]]; then
        last_pid="$pid"
        log="$(adb logcat -d -b main --pid="$pid" -s Chess37:I)"
        if grep -Fq 'Chess Android UI ready' <<< "$log"; then
            sleep 2
            if [[ "$(adb shell pidof "$package" | tr -d '\r')" == "$pid" ]]; then
                echo 'Chess submitted its first frame and stayed running.'
                exit 0
            fi
            echo 'Chess37 exited or restarted after its first frame.' >&2
            break
        fi
    fi
    sleep 1
done

if [[ -n "$last_pid" ]]; then
    adb logcat -d -b main --pid="$last_pid" -s Chess37:V Qt:V QtCore:V || true
    adb logcat -d -b main --pid="$last_pid" -t 200 || true
fi
adb logcat -d -b crash -t 100 || true
adb shell dumpsys window windows | grep -E 'mCurrentFocus|com\.kourosh37\.chess' | head -n 25 || true
echo 'The Android startup test could not verify a Chess37 frame and a stable process.' >&2
exit 1
