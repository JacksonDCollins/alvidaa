#!/bin/sh
# RAM-light monitor only. The existing pinned Node recovery runs after loss or
# expiry, when the native owner/GUI teardown can release its working memory.
bb=$1
parent=$2
start=$3
expected=$4
node=$5
restore=$6
plan=$7
ready=$8
lease=$9
trap 'exit 0' TERM INT
IFS=' ' read -r uptime rest < /proc/uptime || exit 125
beg=${uptime%%.*}
announced=0
while :; do
 IFS= read -r stat < "/proc/$parent/stat" || break
 tail=${stat##*) }
 set -- $tail
 [ "$#" -ge 20 ] || break
 shift 19
 [ "$1" = "$start" ] || break
 [ "/proc/$parent/exe" -ef "$expected" ] || break
 IFS=' ' read -r uptime rest < /proc/uptime || break
 now=${uptime%%.*}
 if [ -n "$lease" ]; then
  IFS= read -r renewed < "$lease" || break
  case "$renewed" in ' '|''|*[!0-9]*) break;; esac
  [ "$renewed" -le "$now" ] && [ "$((now-renewed))" -lt 15 ] || break
 else
  [ "$((now-beg))" -lt 210 ] || break
 fi
 if [ "$announced" -eq 0 ]; then
  printf 'READY\n' > "$ready" || exit 125
  announced=1
 fi
 "$bb" sleep 0.5 || break
done
exec "$node" "$restore" --restore-now "$plan"
