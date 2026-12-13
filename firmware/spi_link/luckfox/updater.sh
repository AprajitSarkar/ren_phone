#!/bin/sh
# Updater Luckfox (dijalankan launcher S99splfsd). Bisa diupdate dari HP.
# $ROOT/.update: <nama>.new + READY ("<nama> <sha256>") + ok ("<sha256>") ditulis ESP32;
#                ver.<nama> + state ("trial|ok|rollback|badhash <nama> <sha>") ditulis script ini.
BASE=${BASE:-/userdata}; ROOT=${ROOT:-$BASE/accretion}; UP=$ROOT/.update
LOG=${LOG:-/tmp/splfsd.log}; TICK=${TICK:-2}; TRIES=${TRIES:-45}
SELF=$BASE/updater.sh; BIN=$BASE/splfsd; CONF=$BASE/splfsd.conf
PID=

# LFX_ROOT_V1: pilih folder data. Urutan: kartu SD yang ter-mount, pilihan sebelumnya, partisi NAND
# dengan ruang kosong >= MINKB, terakhir /userdata. File lama DISALIN (tidak dihapus).
SDDIR=${SDDIR-/mnt/sdcard}; NANDS=${NANDS-"/root /oem"}; MINKB=${MINKB:-8192}
MOUNTS=${MOUNTS:-/proc/mounts}; SAVED=$BASE/accretion.root
freekb() { df -kP "$1" 2>/dev/null | awk 'NR==2{print $4}'; }
usable() { mkdir -p "$1" 2>/dev/null && : 2>/dev/null >"$1/.w" && rm -f "$1/.w"; }
migrate() {                              # $1 = folder lama, $2 = folder baru
  for f in "$1"/* "$1"/.[!.]*; do
    [ -e "$f" ] || continue
    t=$2/${f##*/}
    [ "${f##*/}" = .update ] && continue
    [ -e "$t" ] && continue
    cp -r "$f" "$t" 2>/dev/null || { rm -rf "$t"; echo "gagal salin $f" >>"$LOG"; }
  done
}
pickroot() {
  old=$(cat "$SAVED" 2>/dev/null); [ -d "$old" ] || old=$ROOT
  new=
  if grep -q " $SDDIR " "$MOUNTS" 2>/dev/null && usable "$SDDIR/accretion"; then
    new=$SDDIR/accretion
  elif [ "$old" != "$ROOT" ] && [ "$old" != "$SDDIR/accretion" ] && usable "$old"; then
    new=$old
  else
    best=$MINKB
    for d in $NANDS; do
      [ -d "$d" ] || continue
      k=$(freekb "$d"); [ -n "$k" ] && [ "$k" -ge "$best" ] && usable "$d/accretion" && { best=$k; new=$d/accretion; }
    done
  fi
  [ -n "$new" ] || new=$ROOT
  if [ "$new" != "$old" ]; then
    mkdir -p "$new/.update"
    rm -f "$new/.update/READY" "$new/.update/ok" "$new/.update/PLAY" "$new/.update/state"
    migrate "$old" "$new"; sync
  fi
  echo "$new" >"$SAVED"; ROOT=$new; UP=$ROOT/.update
  echo "folder data: $ROOT ($(freekb "$ROOT") KB kosong)" >>"$LOG"
}

path_of() {
  case "$1" in
    updater) echo "$SELF" ;; splfsd) echo "$BIN" ;; conf) echo "$CONF" ;; doom) echo "$BASE/doom" ;; rgatest) echo "$BASE/rga_test" ;;
    *) return 1 ;;
  esac
}
sha()     { sha256sum "$1" | cut -d' ' -f1; }
vers()    { for n in updater splfsd conf doom rgatest; do f=$(path_of $n); if [ -f "$f" ]; then sha "$f" >"$UP/ver.$n"; else rm -f "$UP/ver.$n"; fi; done; }
start_d() { $BIN $(tr -d '\r' <"$CONF" | grep -v '^#' | head -n 1) -r "$ROOT" >>"$LOG" 2>&1 & PID=$!; }
halt_d()  { [ -n "$PID" ] && kill $PID 2>/dev/null && wait $PID 2>/dev/null; PID=; }
alive()   { [ -n "$PID" ] && kill -0 $PID 2>/dev/null; }
kdoom()   { [ -n "$DP" ] && kill $DP 2>/dev/null; }
# DOOM_PLAY_V1: tanda untuk ESP32 bahwa "main DOOM dari HP" siap (updater ini + program doom terpasang).
# Ditulis hanya saat berubah, supaya flash tidak ditulis tiap TICK.
playcap() {
  if [ -x "$BASE/doom" ]; then [ -f "$UP/play.ok" ] || echo 1 >"$UP/play.ok"; else rm -f "$UP/play.ok"; fi
}
# ESP32 menulis $UP/PLAY (isi: nama file WAD di $ROOT). Daemon file berhenti, doom memakai SPI yang sama,
# lalu daemon file hidup lagi begitu doom selesai (HP keluar dari app, tombol keluar, atau link putus).
play() {
  wad=$(tr -d '\r' <"$UP/PLAY" | head -n 1); rm -f "$UP/PLAY"
  case "$wad" in ''|*[!A-Za-z0-9._-]*) state playerr badname; return ;; esac
  d=$(path_of doom)
  if [ ! -x "$d" ] || [ ! -f "$ROOT/$wad" ]; then state playerr nofile "$wad"; return; fi
  cl=$(tr -d '\r' <"$CONF" | grep -v '^#' | head -n 1)
  hs=$(echo "$cl" | sed -n 's/.*-g *\([0-9][0-9]*\).*/\1/p'); [ -n "$hs" ] || hs=54
  sp=$(echo "$cl" | sed -n 's/.*-s *\([0-9][0-9]*\).*/\1/p')
  halt_d
  ( cd "$ROOT" && exec "$d" -iwad "$ROOT/$wad" -hs "$hs" ${sp:+-spihz $sp} ) >>"$LOG" 2>&1 &
  DP=$!
  state playing "$wad"
  wait $DP; DP=
  state play-ended "$wad"
  start_d
}
restore() { [ -f "$1.old" ] && mv -f "$1.old" "$1"; rm -f "$1.trial"; sync; }
state()   { echo "$*" >"$UP/state"; }
confirm() {
  i=0
  while [ $i -lt $TRIES ] && alive; do
    [ "$(cat "$UP/ok" 2>/dev/null)" = "$1" ] && return 0
    sleep $TICK; i=$((i+1))
  done
  return 1
}

apply() {
  read -r name want <"$UP/READY"; rm -f "$UP/READY" "$UP/ok"
  new=$UP/$name.new
  dst=$(path_of "$name") || { state badhash "$name" "$want"; return; }
  if [ ! -f "$new" ] || [ "$(sha "$new")" != "$want" ] || { [ "$name" = updater ] && ! sh -n "$new"; }; then
    state badhash "$name" "$want"; return
  fi
  cp "$new" "$dst.next" && chmod +x "$dst.next" || return
  if [ -f "$dst" ]; then cp "$dst" "$dst.old" && chmod +x "$dst.old" || return; fi
  rm -f "$new"
  if [ "$name" = doom ]; then            # program manual: tidak ada uji coba, versi lama ada di doom.old
    mv -f "$dst.next" "$dst"; sync; vers; state ok "$name" "$want"; return
  fi
  if [ "$name" = rgatest ]; then         # RGA_OTA_V1: pasang, jalankan sekali, hasil terbaca di HP
    mv -f "$dst.next" "$dst"; sync; vers; state ok "$name" "$want"
    "$dst" >"$ROOT/rga_test.txt" 2>&1 &
    return
  fi
  echo "$want" >"$dst.trial"; sync
  sleep $TICK                            # beri waktu balasan terakhir sampai ke ESP32
  halt_d; mv -f "$dst.next" "$dst"
  [ "$name" = updater ] && exit 0        # launcher menjalankan updater baru dan mengawasinya
  start_d; vers; state trial "$name" "$want"
  if confirm "$want"; then
    rm -f "$dst.trial" "$UP/ok"; sync; state ok "$name" "$want"
  else
    halt_d; restore "$dst"; start_d; vers; state rollback "$name" "$want"
  fi
}

{ [ "$BASE" = /userdata ] || [ -n "${PICK:-}" ]; } && pickroot
mkdir -p "$UP"
[ -f "$CONF" ] || echo "-g 54 -a 55" >"$CONF"
[ -f "$BIN.trial" ] && restore "$BIN"    # listrik mati di tengah uji coba
[ -f "$CONF.trial" ] && restore "$CONF"
trap 'kdoom; halt_d; exit 0' TERM INT
start_d; vers
if [ -f "$SELF.trial" ]; then            # kita versi baru yang sedang diuji
  want=$(cat "$SELF.trial")
  state trial updater "$want"
  if confirm "$want"; then rm -f "$SELF.trial" "$UP/ok"; sync; state ok updater "$want"
  else halt_d; exit 1; fi
fi
while true; do
  sleep $TICK
  alive || start_d
  playcap
  [ -f "$UP/PLAY" ] && play
  [ -f "$UP/READY" ] && apply
done
