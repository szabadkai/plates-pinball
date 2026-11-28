#!/bin/sh
# MinUI tool pak: Tools/tg5040/The Three Wanderers.pak
cd "$(dirname "$0")"
# Full clocks while playing; the previous governors come back on exit.
SAVED=""
for g in /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor /sys/class/devfreq/*/governor; do
  [ -w "$g" ] || continue
  SAVED="$SAVED $g=$(cat "$g")"
  echo performance > "$g" 2>/dev/null
done
{
  echo "governors:$SAVED"
  for f in /sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq /sys/class/devfreq/*/cur_freq; do [ -r "$f" ] && echo "$f $(cat "$f")"; done
} > log.txt 2>&1
./wanderers >> log.txt 2>&1
for kv in $SAVED; do echo "${kv#*=}" > "${kv%%=*}" 2>/dev/null; done
