#!/bin/sh
# BasedOS Update (GKD 350H Ultra): updates the BasedOS layer under NextUI, the same job as spruce's
# basedosUpdate.sh. A newer update already on the card is used as it is; otherwise the newest
# release is downloaded to the card, checked, and BasedOS is asked to install it at the next boot
# (basedos-update request). MinUI.pak/launch.sh restarts the device when /tmp/reboot is there.
# Everything shows on show2's screen (logo, text, progress bar), never a black or still one.

: "${SDCARD_PATH:=/mnt/SDCARD}"
: "${LOGS_PATH:=$SDCARD_PATH/.userdata/gkd350hultra/logs}"
: "${POWER_SUPPLY:=/sys/class/power_supply}"
LOG="$LOGS_PATH/basedos-update.txt"
LOGO="$SDCARD_PATH/.system/res/logo.png"
FIFO=/tmp/show2.fifo
MIN_BATTERY=15
MIN_SPARE_MB=50

mkdir -p "$LOGS_PATH"

log() {
	echo "$(date '+%F %T') $*" >> "$LOG"
}

PART=""      # the download in progress, removed on any exit
SHOW_PID=""

cleanup() {
	[ -n "$PART" ] && rm -f "$PART"
	exec 3>&-
	# SDL takes SIGTERM badly, so -9 (as boot.sh and MinUI.pak do)
	killall -9 show2.elf > /dev/null 2>&1
	rm -f "$FIFO"
}
trap cleanup EXIT
trap 'log "stopped by a signal"; exit 1' INT TERM HUP

# show2 in daemon mode, text $1. Its fifo is held open read-write (fd 3) once it exists: a write
# then never waits for a reader, and show2 doesn't see the pipe close between messages.
start_show() {
	exec 3>&-
	killall -9 show2.elf > /dev/null 2>&1
	rm -f "$FIFO"
	show2.elf --mode=daemon --image="$LOGO" --text="$1" --logoheight=256 --fontsize=32 \
		--progress=-1 > /dev/null 2>&1 &
	SHOW_PID=$!
	_n=0
	while [ ! -p "$FIFO" ] && [ "$_n" -lt 20 ] && kill -0 "$SHOW_PID" 2>/dev/null; do
		sleep 0.25
		_n=$((_n + 1))
	done
	# (a failed exec would end this script, so only when the fifo is there)
	[ -p "$FIFO" ] && exec 3<>"$FIFO"
}

# bring show2 back if it died, so the screen is never left black
ensure_show() {
	[ -n "$SHOW_PID" ] && kill -0 "$SHOW_PID" 2>/dev/null && return 0
	start_show "$1"
}

# say <text>: one line on screen (and in the log)
say() {
	log "$1"
	ensure_show "$1"
	echo "TEXT:$1" >&3 2>/dev/null
}

# progress <percent>, or -1 for the moving bar (busy, no figure)
progress() {
	ensure_show ""
	echo "PROGRESS:$1" >&3 2>/dev/null
}

# show <seconds> <text>: a message that stays up a while
show() {
	progress 0
	say "$2"
	sleep "$1"
}

# fail <text> [more text]: refuse and leave
fail() {
	show 5 "$1"
	[ -n "$2" ] && show 7 "$2"
	exit 1
}

# the installed build, from /etc/basedos-release (BASEDOS_BUILD=v0.0.2-...)
installed_build() {
	sed -n 's/^BASEDOS_BUILD=//p' "${BASEDOS_RELEASE:-/etc/basedos-release}" 2>/dev/null | head -n 1
}

# a charger in, or enough charge: an update that stops half way isn't one to risk on a low battery
battery_ok() {
	_cap=$(cat "$POWER_SUPPLY/battery/capacity" 2>/dev/null)
	_chg=$(cat "$POWER_SUPPLY/bq25890-charger/online" 2>/dev/null)
	log "battery ${_cap:-?}%, charger ${_chg:-?}"
	[ "${_chg:-0}" = "1" ] && return 0
	case "$_cap" in ''|*[!0-9]*) return 1 ;; esac
	[ "$_cap" -ge "$MIN_BATTERY" ]
}

check_battery() {
	battery_ok || fail "Charge the device to at least $MIN_BATTERY% or plug it in, then try again"
}

# Tell BasedOS to install the update at the next boot, then restart.
install_and_restart() {
	_what=$1
	say "Preparing the install of $_what"
	progress -1
	if ! basedos-update request >> "$LOG" 2>&1; then
		fail "BasedOS couldn't be told to install the update. It stays on the card" \
			"Hold Select at power on, then Update BasedOS, Install from SD card"
	fi
	show 5 "Restarting to install $_what"
	touch /tmp/reboot
	exit 0
}

BUILD=$(installed_build)
log "basedos update: installed ${BUILD:-unknown}"
start_show "Looking for a BasedOS update"
progress -1

# a. an update already on the card that this build can take: no download
ON_CARD=""
ON_CARD_BUILD=""
while IFS='|' read -r _path _build _state _why; do
	if [ "$_state" = "new" ] && [ -z "$ON_CARD" ]; then
		ON_CARD=$_path
		ON_CARD_BUILD=$_build
	fi
done <<EOF2
$(basedos-update list 2>> "$LOG")
EOF2

if [ -n "$ON_CARD" ]; then
	log "update on the card: $ON_CARD ($ON_CARD_BUILD)"
	check_battery
	install_and_restart "BasedOS ${ON_CARD_BUILD:-update}"
fi

# b. the newest release
LATEST=$(basedos-update latest release 2>> "$LOG")
RC=$?
case $RC in
0) ;;
3) fail "Couldn't reach GitHub to look for an update" "Check the Wi-Fi connection and try again" ;;
4) fail "No BasedOS release has an update for this device" ;;
*) fail "Looking for an update failed (code $RC)" ;;
esac

IFS='|' read -r TAG FILE URL SIZE SHA STATE <<EOF2
$LATEST
EOF2
log "latest: $TAG $FILE $SIZE bytes, sha256 ${SHA:-unknown}, $STATE"

if [ "$STATE" != "new" ]; then
	show 5 "BasedOS ${BUILD:-$TAG} is up to date"
	exit 0
fi

# c. download it
case "$FILE" in
''|*/*|*'|'*) fail "The release names an odd update file; not downloading it" ;;
esac
[ -n "$URL" ] || fail "The release has no download address for this device"
[ -n "$SHA" ] || fail "The release gives no checksum for $TAG, so it isn't downloaded" \
	"Install it by hand: hold Select at power on, then Update BasedOS"
case "$SIZE" in ''|*[!0-9]*) SIZE=0 ;; esac

check_battery

NEED_KB=$((SIZE / 1024 + MIN_SPARE_MB * 1024))
FREE_KB=$(df -k "$SDCARD_PATH" | awk 'END { print $4 + 0 }')
if [ "${FREE_KB:-0}" -lt "$NEED_KB" ]; then
	fail "Not enough free space on the card: $((NEED_KB / 1024)) MB needed, $((FREE_KB / 1024)) MB free"
fi

PART="$SDCARD_PATH/$FILE.part"
rm -f "$PART"
SIZE_MB=$(((SIZE + 1048575) / 1048576))
say "Downloading BasedOS $TAG"
progress 0
curl -fsSL --connect-timeout 20 --speed-limit 1024 --speed-time 60 -o "$PART" "$URL" 2>> "$LOG" &
CURL_PID=$!
LAST=""
while kill -0 "$CURL_PID" 2>/dev/null; do
	GOT=0
	[ -f "$PART" ] && GOT=$(wc -c < "$PART")
	if [ "$SIZE" -gt 0 ]; then
		PCT=$((GOT * 100 / SIZE))
		[ "$PCT" -gt 100 ] && PCT=100
		NOW="Downloading BasedOS $TAG: $PCT% of $SIZE_MB MB"
	else
		PCT=-1
		NOW="Downloading BasedOS $TAG: $((GOT / 1048576)) MB"
	fi
	if [ "$NOW" != "$LAST" ]; then
		say "$NOW"
		progress "$PCT"
		LAST=$NOW
	fi
	sleep 1
done
if ! wait "$CURL_PID"; then
	fail "The download failed" "Check the Wi-Fi connection and try again"
fi

say "Checking the download"
progress -1
GOT=$(wc -c < "$PART" 2>/dev/null)
if [ "$SIZE" -gt 0 ] && [ "${GOT:-0}" != "$SIZE" ]; then
	log "got ${GOT:-0} bytes of $SIZE"
	fail "The download is incomplete and was deleted" "Try again"
fi
HAVE=$(sha256sum "$PART" | cut -d' ' -f1)
if [ "$HAVE" != "$SHA" ]; then
	log "sha256 $HAVE, wanted $SHA"
	fail "The download is damaged and was deleted" "Try again"
fi
log "checksum ok"

mv -f "$PART" "$SDCARD_PATH/$FILE" || fail "Couldn't save the update on the card"
PART=""
sync

# d. install at the next boot
install_and_restart "BasedOS $TAG"
