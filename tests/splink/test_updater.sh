#!/bin/sh
# Tes launcher + updater dengan daemon tiruan.  Pakai: sh tests/splink/test_updater.sh
L=$(cd "$(dirname "$0")/../.." && pwd)/firmware/spi_link/luckfox
T=$(mktemp -d)
export BASE=$T ROOT=$T/accretion LOG=$T/log PIDF=$T/pid TICK=1 TRIES=5 WAIT=10
UP=$ROOT/.update
fake() { printf '#!/bin/sh\n# %s\nexec sleep 60\n' "$2" >"$1"; chmod +x "$1"; }
sha()  { sha256sum "$1" | cut -d' ' -f1; }
die()  { echo "GAGAL: $*"; kill $P; kill "$(cat "$PIDF")"; exit 1; }
waitfor() { n=0; while [ $n -lt 25 ]; do grep -q "^$1" "$UP/state" 2>/dev/null && return 0; sleep 1; n=$((n+1)); done; die "tidak pernah: $1"; }
push() { rm -f "$UP/state"; H=${3:-$(sha "$T/new")}; cp "$T/new" "$UP/$1.new"; echo "$1 $H" >"$UP/READY"; }
good() { push "$1"; [ "$2" = doom ] || { waitfor trial; echo "$H" >"$UP/ok"; }; waitfor "ok $1"; }
boot() { sh "$L/S99splfsd" run & P=$!; sleep 3; }
stop() { kill $P; kill "$(cat "$PIDF")"; wait $P 2>/dev/null; }

cp "$L/updater.sh" "$T/updater.sh"; fake "$T/splfsd" v1; boot
fake "$T/new" v2; push splfsd x salah; waitfor badhash; grep -q v1 "$T/splfsd" || die badhash
good splfsd; grep -q v2 "$T/splfsd" || die "splfsd v2"
fake "$T/new" v3; push splfsd; waitfor rollback; grep -q v2 "$T/splfsd" || die "rollback splfsd"
echo "-g 99" >"$T/new"; push conf; waitfor rollback; grep -q 54 "$T/splfsd.conf" || die "rollback conf"
fake "$T/new" doom1; good doom doom; grep -q doom1 "$T/doom" || die doom
{ cat "$L/updater.sh"; echo "# v2"; } >"$T/new"; good updater; grep -q "# v2" "$T/updater.sh" || die "updater v2"
for badscript in 'exit 1' 'exec sleep 60'; do
  echo "$badscript" >"$T/new"; push updater; waitfor rollback; grep -q "# v2" "$T/updater.sh" || die "rollback updater"
  sleep 2
done
fake "$T/new" v4; good splfsd                # masih sehat setelah rollback
stop
fake "$T/splfsd" rusak; fake "$T/splfsd.old" v4; echo x >"$T/splfsd.trial"
echo rusak >"$T/updater.sh"; cp "$L/updater.sh" "$T/updater.sh.old"; echo x >"$T/updater.sh.trial"; boot
grep -q v4 "$T/splfsd" || die "pemulihan boot splfsd"
cmp -s "$L/updater.sh" "$T/updater.sh" || die "pemulihan boot updater"
sh "$L/S99splfsd" stop; sleep 3; kill -0 "$(cat "$PIDF")" 2>/dev/null && die "stop tidak mematikan updater"
rm -rf "$T"; echo LULUS
