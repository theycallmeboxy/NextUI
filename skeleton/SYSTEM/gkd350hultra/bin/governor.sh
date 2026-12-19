#!/bin/sh
# governor.sh - CPU, GPU and DDR modes for the GKD 350H Ultra (RK3576S)
# Usage: governor.sh <mode>
# Modes: auto, performance, powersave
#
# As spruce runs this device: the four A72s (policy4, 408-2208 MHz) in every mode, the A53s
# (cpus 0-3) parked, interrupts on cpu4. A72 steps up to 1416 MHz all run at the regulator's
# voltage floor, so powersave stops there.
#   auto         conservative 1008-2016 MHz, GPU simple_ondemand, DDR dmc_ondemand. Not from 408:
#                each frame waits for the GPU and for BasedOS's screen turn, so a game can miss
#                60 fps while the CPU looks half idle and the governor stays at the bottom (GBC
#                with the real-gba shader: 45-49 fps at 408, 60 from 1008). Same voltage as 408.
#   performance  2016 MHz, GPU and DDR at their top
#   powersave    conservative 408-1416 MHz, GPU simple_ondemand, DDR at its lowest

MODE="${1:-auto}"
A72=/sys/devices/system/cpu/cpufreq/policy4
GPU=/sys/class/devfreq/27800000.gpu
DDR=/sys/class/devfreq/dmc

# The A72s online and the A53s parked (cpu0 last, after its interrupts move away). Done when it
# isn't so already: launch.sh calls this around every program, and the state stays put.
parked() {
	[ "$(cat /sys/devices/system/cpu/cpu0/online 2>/dev/null)" = 0 ] || return 1
	for c in 4 5 6 7; do
		[ "$(cat /sys/devices/system/cpu/cpu$c/online 2>/dev/null)" = 1 ] || return 1
	done
}
park_a53s() {
	parked && return 0
	for c in 4 5 6 7; do
		echo 1 > /sys/devices/system/cpu/cpu$c/online 2>/dev/null
	done
	for irq in /proc/irq/[0-9]*; do
		echo f0 > "$irq/smp_affinity" 2>/dev/null
	done
	for c in 1 2 3 0; do
		echo 0 > /sys/devices/system/cpu/cpu$c/online 2>/dev/null
	done
}

# cpu <governor> <min kHz> <max kHz>
cpu() {
	echo "$1" > "$A72/scaling_governor" 2>/dev/null
	# lower the floor first, so a new max below the old min is never refused
	echo 408000 > "$A72/scaling_min_freq"
	echo "$3" > "$A72/scaling_max_freq"
	echo "$2" > "$A72/scaling_min_freq"
}

# devfreq <dir> <governor>
devfreq() {
	[ -d "$1" ] && echo "$2" > "$1/governor" 2>/dev/null
}

park_a53s

case "$MODE" in
	auto)
		cpu conservative 1008000 2016000
		devfreq "$GPU" simple_ondemand
		devfreq "$DDR" dmc_ondemand
		;;
	performance)
		cpu performance 2016000 2016000
		devfreq "$GPU" performance
		devfreq "$DDR" performance
		;;
	powersave)
		cpu conservative 408000 1416000
		devfreq "$GPU" simple_ondemand
		devfreq "$DDR" powersave
		;;
	*)
		echo "governor.sh: unknown mode '$MODE'" >&2
		echo "  Valid modes: auto, performance, powersave" >&2
		exit 1
		;;
esac
exit 0
