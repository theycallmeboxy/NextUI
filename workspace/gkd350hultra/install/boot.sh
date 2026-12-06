#!/bin/sh
# NOTE: becomes .tmp_update/gkd350hultra.sh
#
# GKD 350H Ultra on BasedOS: BasedOS's frontend-session finds .tmp_update/updater on the card and
# runs it; the updater picks this platform from /etc/basedos-release. Installs MinUI.zip and any
# .pakz at the card's root (with progress on screen), then starts NextUI.

PLATFORM="gkd350hultra"
SDCARD_PATH="/mnt/SDCARD"
UPDATE_PATH="$SDCARD_PATH/MinUI.zip"
PAKZ_PATH="$SDCARD_PATH/*.pakz"
SYSTEM_PATH="$SDCARD_PATH/.system"
USERDATA_PATH="$SDCARD_PATH/.userdata/$PLATFORM"
LOGS_PATH="$USERDATA_PATH/logs"
INSTALL_LOG="$LOGS_PATH/install.txt"
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"

mkdir -p "$LOGS_PATH"
echo "install: starting $(date)" > "$INSTALL_LOG"

say() {
	echo "TEXT:$*" > /tmp/show2.fifo 2>/dev/null || true
	echo "install: $*" >> "$INSTALL_LOG"
}

# show2 runs from a copy in /tmp: MinUI.zip carries .tmp_update/$PLATFORM/show2.elf, and a running
# binary can't be overwritten ("Text file busy"). SDL takes SIGTERM, so show2 is stopped with -9
# (as h700's launch.sh does).
SHOW_DIR=/tmp/nextui-install
show_progress() {
	if [ -z "$SHOWING" ] && [ -x "$SCRIPT_DIR/$PLATFORM/show2.elf" ]; then
		mkdir -p "$SHOW_DIR"
		cp "$SCRIPT_DIR/$PLATFORM/show2.elf" "$SCRIPT_DIR/$PLATFORM/logo.png" "$SHOW_DIR/"
		(cd "$SHOW_DIR" && ./show2.elf --mode=daemon --image="logo.png" --text="$1" \
			--logoheight=256 --progress=-1 >/dev/null 2>&1 &)
		SHOWING=1
		sleep 0.5
	fi
	say "$1"
}

stop_progress() {
	[ -n "$SHOWING" ] && { killall -9 show2.elf 2>/dev/null; SHOWING=; }
}

# one left by an earlier attempt that failed
killall -9 show2.elf 2>/dev/null

# extracts <zip> into <dir>, failing the install on an error
extract() {
	unzip -o "$1" -d "$2" >> "$INSTALL_LOG" 2>&1
	status=$?
	echo "install: unzip $1 exited $status" >> "$INSTALL_LOG"
	[ "$status" = "0" ] || { stop_progress; exit "$status"; }
}

# generic NextUI package install
for pakz in $PAKZ_PATH; do
	[ -e "$pakz" ] || continue
	show_progress "Installing $(basename "$pakz")"
	extract "$pakz" "$SDCARD_PATH"
	rm -f "$pakz"

	if [ -f "$SDCARD_PATH/post_install.sh" ]; then
		say "Setting up $(basename "$pakz")"
		sh "$SDCARD_PATH/post_install.sh" >> "$INSTALL_LOG" 2>&1
		post_status=$?
		echo "install: post_install.sh exited $post_status" >> "$INSTALL_LOG"
		rm -f "$SDCARD_PATH/post_install.sh"
		[ "$post_status" = "0" ] || { stop_progress; exit "$post_status"; }
	fi
done

# install/update
if [ -f "$UPDATE_PATH" ]; then
	if [ -d "$SYSTEM_PATH/$PLATFORM" ]; then
		show_progress "Updating NextUI"
	else
		show_progress "Installing NextUI"
	fi

	# clean replacement for core paths
	rm -rf "$SYSTEM_PATH/$PLATFORM/bin"
	rm -rf "$SYSTEM_PATH/$PLATFORM/lib"
	rm -rf "$SYSTEM_PATH/$PLATFORM/paks/MinUI.pak"

	extract "$UPDATE_PATH" "$SDCARD_PATH"
	rm -f "$UPDATE_PATH"
	sync
fi

# the installed system finishes setup (also needed after standalone pakz installs)
if [ -x "$SYSTEM_PATH/$PLATFORM/bin/install.sh" ]; then
	"$SYSTEM_PATH/$PLATFORM/bin/install.sh" >> "$INSTALL_LOG" 2>&1
	install_status=$?
	echo "install: install.sh exited $install_status" >> "$INSTALL_LOG"
	[ "$install_status" = "0" ] || { stop_progress; exit "$install_status"; }
fi

stop_progress

# launch NextUI
LAUNCH_PATH="$SYSTEM_PATH/$PLATFORM/paks/MinUI.pak/launch.sh"
if [ -f "$LAUNCH_PATH" ]; then
	echo "install: exec $LAUNCH_PATH" >> "$INSTALL_LOG"
	exec sh "$LAUNCH_PATH"
fi

echo "install: missing $LAUNCH_PATH" >> "$INSTALL_LOG"
exit 1
