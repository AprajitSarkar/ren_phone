#!/bin/sh
# Tes updater S99splfsd dengan daemon tiruan.  Pakai: sh tests/splink/test_updater.sh
S=$(cd "$(dirname "$0")/../.." && pwd)/firmware/spi_link/luckfox/S99splfsd
T=$(mktemp -d); export BIN=$T/splfsd ROOT=$T/root LOG=$T/log TICK=1 TRIES=5
UP=$ROOT/.update
fake() { printf '#!/bin/sh\n# %s\nexec sleep 100\n' "$2" >"$1"; chmod +x "$1"; }
sha()  { sha256sum "$1" | cut -d' ' -f1; }
waitfor() { n=0; while [ $n -lt 15 ]; do grep -q "^$1" "$UP/state" 2>/dev/null && return 0; sleep 1; n=$((n+1)); done; echo "GAGAL: tidak pernah $1"; kill $P; exit 1; }
push() { rm -f "$UP/state"; cp "$T/new" "$UP/splfsd.new"; echo "$1" >"$UP/READY"; }
fake "$BIN" v1; sh "$S" run & P=$!; sleep 2
fake "$T/new" v2; H=$(sha "$T/new")
push salah; waitfor badhash; grep -q v1 "$BIN" || exit 1
push "$H";  waitfor trial;   echo "$H" >"$UP/ok"; waitfor ok; grep -q v2 "$BIN" || exit 1
fake "$T/new" v3; push "$(sha "$T/new")"; waitfor rollback; grep -q v2 "$BIN" || exit 1
printf '#!/bin/sh\nexit 1\n' >"$T/new"; push "$(sha "$T/new")"; waitfor rollback; grep -q v2 "$BIN" || exit 1
kill $P; wait $P 2>/dev/null
fake "$BIN" rusak; fake "$BIN.old" v2; echo x >"$BIN.trial"; sh "$S" run & P=$!; sleep 2
grep -q v2 "$BIN" || { echo "GAGAL: pemulihan boot"; kill $P; exit 1; }
kill $P; wait $P 2>/dev/null; rm -rf "$T"; echo LULUS
