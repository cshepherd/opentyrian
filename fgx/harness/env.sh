# env.sh: where the scripts here find things.  Source it before any of them,
#     . fgx/harness/env.sh
# and say what is elsewhere on your machine in env.local.sh beside it, which git
# ignores: the same names, and what FGX's MAME harness wants (MAME and the like).
if [ -n "$ZSH_VERSION" ]; then eval 'TYR_HARNESS=${(%):-%x}'; else TYR_HARNESS=${BASH_SOURCE:-$0}; fi
TYR_HARNESS=$(cd "$(dirname "$TYR_HARNESS")" && pwd)
TYR_SRC=$(cd "$TYR_HARNESS/../.." && pwd)
TYR_FGX=$TYR_SRC/../fgx             # an FGX checkout: its MAME harness runs the tests
TYR_BUILD=$TYR_SRC/../fgx-tyrian    # the FGX checkout that builds the game
TYR_DATA=$TYR_SRC/../tyrian21       # Tyrian 2.1's own files
TYR_WORK=/tmp/tyr                   # images, builds and results; setup.sh makes it
TYR_PROFILE=$TYR_WORK/profile       # a profile from a real machine, for cache/cfit.py and its like
TYR_BANK=6e                         # where FGX in MAME loads the game's first code segment, hex; it moves
                                    # when the libraries change size: bankmap.py LD_DIR GSCACHE_FILE says
[ -f "$TYR_HARNESS/env.local.sh" ] && . "$TYR_HARNESS/env.local.sh"
export TYR_HARNESS TYR_SRC TYR_FGX TYR_BUILD TYR_DATA TYR_WORK TYR_PROFILE TYR_BANK
