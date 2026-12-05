#!/usr/bin/env bash
set -euo pipefail

apk="${1:?Usage: test_android_apk.sh <signed-apk>}"
package=com.kourosh37.chess
activity="$package/org.qtproject.qt.android.bindings.QtActivity"

adb install -r "$apk"
adb shell am force-stop "$package"
log_start="$(adb shell "date '+%m-%d %H:%M:%S.000'" | tr -d '\r')"
adb shell am start -W -n "$activity"

for ((attempt = 0; attempt < 30; ++attempt)); do
    pid="$(adb shell pidof "$package" | tr -d '\r' || true)"
    if [[ -n "$pid" ]]; then
        log="$(adb logcat -d -T "$log_start" --pid="$pid")"
        if grep -Fq 'Chess Android UI ready' <<< "$log"; then
            sleep 2
            [[ "$(adb shell pidof "$package" | tr -d '\r')" == "$pid" ]]
            echo 'Chess rendered its first frame and stayed running.'
            exit 0
        fi
    fi
    sleep 1
done

adb logcat -d -T "$log_start"
echo 'Chess did not render its first frame on Android.' >&2
exit 1
