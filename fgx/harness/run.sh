#!/bin/sh
# Env for MAME runs on this Mac (see memory: mame-on-this-machine)
export PATH=/tmp/scratch/bin:$PATH MAME=/tmp/scratch/mame/mame FGX_MAME_SUPPORT="$HOME/Library/Application Support/Ample" FGX_MAME_HDSLOT=cffa2 FGX_MAME_PRIMARY=inject FGX_MAME_BOOT_S=32 FGX_ALLOW_STALE=1
export FGX_MAME_A2CFG=${A2CFG:-7}
cd $HOME/Desktop/work/fgx && exec python3 tools/mame_test/run.py --headless --no-state --fresh "$@"
