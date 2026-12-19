#!/bin/sh

cd "$(dirname "$0")" || exit 1

HOME="$SDCARD_PATH"
CFG="gkd350hultra.cfg"

./NextCommander --config $CFG
