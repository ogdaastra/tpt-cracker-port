#!/usr/bin/env bash
# Tries every reaction of the chemistry packs in a native build of the game, without a window.
#
#   tests/chemistry/run.sh <build dir>          all reactions
#   ONLY=nuclear tests/chemistry/run.sh <dir>   those whose pack or formula contains this
#
# Prints the rows that were never seen to react. Exit code 1 if there are any that unseen.txt doesn't list.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
game="$(cd "$1" && pwd)/powder"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
cp "$here/reactions.lua" "$work/autorun.lua"
export OUT="$work/result.txt" SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
(cd "$work" && exec "$game" ddir "$work" > "$work/log.txt" 2>&1) &
pid=$!
# The native game doesn't always exit by itself: wait for the report, then stop it
for ((s = 0; s < ${LIMIT:-900}; s++)); do
	[ -s "$OUT" ] && break
	kill -0 "$pid" 2> /dev/null || break
	sleep 1
done
sleep 1
kill -9 "$pid" 2> /dev/null || true
wait "$pid" 2> /dev/null || true
if [ ! -s "$OUT" ]; then
	echo "no result; the game said:" && tail -20 "$work/log.txt"
	exit 1
fi
cat "$OUT"
# "NOT SEEN pack   formula   [conditions]" against the lines "pack formula" of unseen.txt
new="$(sed -n 's/^NOT SEEN *//; T; s/ *\[at .*//; s/  */ /g; p' "$OUT" | grep -vxFf <(grep -v '^#' "$here/unseen.txt") || true)"
[ -z "$new" ] || { echo "not in unseen.txt:" && echo "$new" && exit 1; }
