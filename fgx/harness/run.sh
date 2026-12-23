#!/bin/sh
# run.sh TEST...: a run of FGX's MAME harness with env.sh's settings; A2CFG=5 is a 12 MHz TransWarp, the default 7 one of 16 MHz
export FGX_ALLOW_STALE=1 FGX_MAME_A2CFG=${A2CFG:-7}
cd "${TYR_FGX:?source env.sh first}" && exec python3 tools/mame_test/run.py --headless --no-state --fresh "$@"
