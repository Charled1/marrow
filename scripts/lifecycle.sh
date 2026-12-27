#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# Usage: scripts/lifecycle.sh [example]. Farm by default; install it first with scripts/android.sh.
# Sends the app to the background and back 20 times. Fails on a crash, a missed window or growing memory.
# The rounds run on the phone itself, so a dropped adb connection does not cut them short.
set -euo pipefail
P=io.github.charled1.marrow.${1:-farm}
T=/data/local/tmp/marrow-lifecycle
adb shell "cat > $T.sh" <<EOF
open() { monkey -p $P -c android.intent.category.LAUNCHER 1 >/dev/null 2>&1; }
pss() { dumpsys meminfo $P | grep -m1 'TOTAL PSS' | tr -s ' ' | cut -d' ' -f4; }
rm -f $T.txt; logcat -c; open; sleep 2
pid=\$(pidof $P); before=\$(pss)
i=0; while [ \$i -lt 20 ]; do input keyevent KEYCODE_HOME; sleep 0.9; open; sleep 0.8; i=\$((i+1)); done; sleep 2.5
after=\$(pss); logcat -d -s 'Marrow:*' > $T.log
echo "\$(grep -c 'window closed' $T.log) \$(grep -c 'window .* open,' $T.log) \$(grep -c 'sound open,.*AAUDIO_OK' $T.log) \$(grep -ciE 'failed|gl error 0x[1-9]|sound trap [1-9]' $T.log) \$before \$after \$pid \$(pidof $P)" > $T.tmp
mv $T.tmp $T.txt
EOF
adb shell "rm -f $T.txt; setsid nohup sh $T.sh >/dev/null 2>&1 &"
result=
for _ in $(seq 1 45); do
    sleep 2
    result=$(adb shell "cat $T.txt 2>/dev/null" 2>/dev/null || true)
    [ -n "$result" ] && break
done
read -r closed opened heard bad before after pid now <<<"${result:-0 0 0 1 0 0 none lost}"
echo "closed $closed, opened $opened, sound $heard, errors $bad, memory $before -> $after KB, pid $pid -> $now"
if [ "$closed" -ge 20 ] && [ "$opened" -ge 20 ] && [ "$heard" -ge 20 ] && [ "$bad" = 0 ] && [ "$pid" = "$now" ] && [ $((after - before)) -lt 20000 ]; then
    echo PASS
else
    echo FAIL; exit 1
fi
