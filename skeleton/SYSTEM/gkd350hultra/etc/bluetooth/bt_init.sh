#!/bin/sh
# Bluetooth on the GKD 350H Ultra: not wired up yet. BasedOS doesn't start BlueZ for frontends
# (and NextUI's Bluetooth code expects bluealsa); this only records that it was asked.
LOG_DIR="${LOGS_PATH:-/mnt/SDCARD/.userdata/gkd350hultra/logs}"
mkdir -p "$LOG_DIR" 2>/dev/null
echo "$(date '+%Y-%m-%d %H:%M:%S') bt_init: '$1' asked; Bluetooth is not supported on this device yet" >> "$LOG_DIR/bluetooth.txt"
exit 0
