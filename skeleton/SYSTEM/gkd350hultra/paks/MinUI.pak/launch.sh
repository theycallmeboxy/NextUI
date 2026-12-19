#!/bin/sh
# MinUI.pak for the GKD 350H Ultra on BasedOS (Rockchip RK3576S)

export PLATFORM="gkd350hultra"
export DEVICE="gkd350hultra" # one model: Settings (settings.cpp DeviceInfo) and minarch's device tag
export SDCARD_PATH="/mnt/SDCARD"
export BIOS_PATH="$SDCARD_PATH/Bios"
export ROMS_PATH="$SDCARD_PATH/Roms"
export SAVES_PATH="$SDCARD_PATH/Saves"
export CHEATS_PATH="$SDCARD_PATH/Cheats"
export SYSTEM_PATH="$SDCARD_PATH/.system/$PLATFORM"
export CORES_PATH="$SYSTEM_PATH/cores"
export USERDATA_PATH="$SDCARD_PATH/.userdata/$PLATFORM"
export SHARED_USERDATA_PATH="$SDCARD_PATH/.userdata/shared"
export LOGS_PATH="$USERDATA_PATH/logs"
export HOOKS_PATH="$USERDATA_PATH/.hooks"
export HOME="$USERDATA_PATH"
LAUNCH_LOG="$LOGS_PATH/launch.txt"

# NextUI's programs and libraries first, then BasedOS's (the portrait panel is turned by a
# DRM library BasedOS preloads into every program; stock's Mali GLES comes through its library
# path).
export PATH="$SYSTEM_PATH/bin:$PATH"
export LD_LIBRARY_PATH="$SYSTEM_PATH/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
# The built-in pad has no udev entry on BasedOS.
export SDL_JOYSTICK_DISABLE_UDEV=1
# BasedOS has no zoneinfo: NextUI's own, and the zone chosen in Settings (read again before each
# program starts, so a change applies at once).
export TZDIR="$SYSTEM_PATH/zoneinfo"
load_timezone() {
	if [ -s "$USERDATA_PATH/timezone" ]; then
		TZ=$(cat "$USERDATA_PATH/timezone")
		export TZ
	fi
}
load_timezone

#######################################

# BasedOS's poweroff and reboot return at once and shut down cleanly (rcK) in the background.
# Wait for that here: this script is the frontend BasedOS started (the updater and boot.sh exec
# into it), and if it ended, BasedOS would start NextUI again in the middle of the shutdown.
shutdown_now() {
	if [ -f "/tmp/reboot" ]; then
		reboot
	else
		poweroff
	fi
	while :; do sleep 60; done
}

[ -f "/tmp/poweroff" ] || [ -f "/tmp/reboot" ] && shutdown_now

#######################################

mkdir -p "$BIOS_PATH" "$ROMS_PATH" "$SAVES_PATH" "$CHEATS_PATH"
mkdir -p "$USERDATA_PATH" "$LOGS_PATH" "$HOOKS_PATH" "$SHARED_USERDATA_PATH/.minui"
echo "launch: starting $(date)" > "$LAUNCH_LOG"

export IS_NEXT="yes"

# clear shadercache unconditionally, until it properly invalidates itself
rm -rf "$SDCARD_PATH/.shadercache"

#######################################

sh "$SYSTEM_PATH/bin/governor.sh" "auto"

keymon.elf > "$LOGS_PATH/keymon.txt" 2>&1 &
batmon.elf > "$LOGS_PATH/batmon.txt" 2>&1 &

# network time (BusyBox ntpd; it retries until Wi-Fi is up), on unless turned off in Settings
if [ "$(cat "$USERDATA_PATH/ntp" 2>/dev/null)" != "0" ]; then
	ntpd -p pool.ntp.org -S "$SYSTEM_PATH/bin/ntp-event" > /dev/null 2>&1
fi

# start fresh, will be populated on the next connect
rm -f "$USERDATA_PATH/.asoundrc"
# audiomon: USB-C DACs work (it watches the kernel's sound card events, which need no udevd).
# Bluetooth headsets still aren't wired up: BasedOS doesn't start D-Bus by itself, and audiomon
# carries on without it.
audiomon.elf > "$LOGS_PATH/audiomon.txt" 2>&1 &

# Bluetooth: not wired up on BasedOS yet (bt_init.sh says so in its log)
bluetoothon=$(nextval.elf bluetooth | sed -n 's/.*"bluetooth": \([0-9]*\).*/\1/p')
if [ "$bluetoothon" = "0" ]; then
	"$SYSTEM_PATH/etc/bluetooth/bt_init.sh" stop > /dev/null 2>&1 &
else
	"$SYSTEM_PATH/etc/bluetooth/bt_init.sh" start > /dev/null 2>&1 &
fi

# wifi handling
# on by default, disable based on systemval setting
wifion=$(nextval.elf wifi | sed -n 's/.*"wifi": \([0-9]*\).*/\1/p')
if [ "$wifion" = "0" ]; then
	"$SYSTEM_PATH/etc/wifi/wifi_init.sh" stop > /dev/null 2>&1 &
else
	"$SYSTEM_PATH/etc/wifi/wifi_init.sh" start > /dev/null 2>&1 &
fi

#######################################

AUTO_PATH="$USERDATA_PATH/auto.sh"
if [ -f "$AUTO_PATH" ]; then
	"$AUTO_PATH"
fi

# Composable boot hooks (run after auto.sh for backward compatibility)
"$SYSTEM_PATH/bin/run_hooks.sh" boot.d

cd "$(dirname "$0")"

#######################################
# Hook system

parse_hook_cmd() {
	HOOK_CMD="$1"
	HOOK_EMU_PATH=$(echo "$HOOK_CMD" | sed "s/^'\\([^']*\\)'.*/\\1/")
	_remainder=$(echo "$HOOK_CMD" | sed "s/^'[^']*'//")
	if echo "$_remainder" | grep -q "'"; then
		HOOK_TYPE="rom"
		HOOK_ROM_PATH=$(echo "$_remainder" | sed "s/.*'\\([^']*\\)'.*/\\1/")
	else
		HOOK_TYPE="pak"
		HOOK_ROM_PATH=""
	fi
	[ -f /tmp/last.txt ] && HOOK_LAST=$(cat /tmp/last.txt) || HOOK_LAST=""
	export HOOK_CMD HOOK_EMU_PATH HOOK_TYPE HOOK_ROM_PATH HOOK_LAST
}

#######################################

# kill show2.elf if running
killall -9 show2.elf > /dev/null 2>&1 || true

EXEC_PATH="/tmp/nextui_exec"
NEXT_PATH="/tmp/next"
touch "$EXEC_PATH" && sync
while [ -f "$EXEC_PATH" ]; do
	load_timezone
	echo "launch: starting nextui.elf $(date)" >> "$LAUNCH_LOG"
	STARTED=$(cut -d. -f1 /proc/uptime)
	nextui.elf > "$LOGS_PATH/nextui.txt" 2>&1
	EXIT_CODE=$?
	echo "launch: nextui.elf exited $EXIT_CODE $(date)" >> "$LAUNCH_LOG"
	# A crash right away (a failing status, no program asked for, within 15 s) ends this session
	# instead of looping here: BasedOS starts NextUI again, and after five quick exits in a row
	# stops and says the frontend isn't starting. What this script started goes with it.
	if [ "$EXIT_CODE" -ne 0 ] && [ ! -f "$NEXT_PATH" ] &&
		[ $(( $(cut -d. -f1 /proc/uptime) - STARTED )) -lt 15 ]; then
		echo "launch: nextui.elf failed at start; leaving it to BasedOS" >> "$LAUNCH_LOG"
		killall keymon.elf batmon.elf audiomon.elf ntpd 2>/dev/null
		exit 1
	fi
	# default launched paks to performance, they can change it themselves after launch if they want
	sh "$SYSTEM_PATH/bin/governor.sh" "performance"

	if [ -f "$NEXT_PATH" ]; then
		load_timezone
		CMD="$(cat "$NEXT_PATH")"
		parse_hook_cmd "$CMD"
		"$SYSTEM_PATH/bin/run_hooks.sh" pre-launch.d
		eval "$CMD"
		"$SYSTEM_PATH/bin/run_hooks.sh" post-launch.d
		rm -f "$NEXT_PATH"
		# reset to performance when exiting, UI will reset to auto if needed
		sh "$SYSTEM_PATH/bin/governor.sh" "performance"
	fi

	[ -f "/tmp/poweroff" ] || [ -f "/tmp/reboot" ] && shutdown_now
done

touch /tmp/poweroff
shutdown_now
