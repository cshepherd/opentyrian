The network game, tested: FGX in MAME with an Uthernet II against the desktop
build, both flown by a script (`src/trace_pilot.c`), their state logs compared
tick by tick. `../env.sh` first, as for the rest of the harness.

**MAME** needs a wire. Its own modules want root on a Mac, so
`mame-netwire.cpp` takes the place of `src/osd/modules/netdev/taptun.cpp`: with
`FGX_NETSWITCH=port` it sends Ethernet frames as datagrams on 127.0.0.1 to
`netswitch.py`, which answers ARP, ping and DHCP, carries UDP between the IIgs
and this machine, and TCP connections that the IIgs makes to it, and can delay
and lose the game's packets. `MAME_NET` in
`env.local.sh` is that MAME.

- `build_desktop.sh`: the desktop trace build with the network game. It has no
  need of SDL2_net: `fgx/port/fgx_net.c` is BSD sockets here too.
- `run.sh TAG OUT TICKS [NAME=VALUE...]`: a game of `img/tyr_TAG.fs`, and
  whether the two agree. `SW="--delay 15 --jitter 10 --loss 2"` is the wire.
  `TYR_SHOTS=1` logs every shot too. `NOSTATE=1` is for timing: the state log
  takes the IIgs most of a tick.
- `cost.py DIR`: ticks, and what the network takes of them. `PCS=1` and
  `kprof.py` say where, the kernel and the network stack included.
- `hwcost.py`: the same from a `GSCACHE=file` run with `GUEST=TYR_PROF=1`, as it
  would be on a TransWarp GS: MAME does not charge for cache misses.
- `hwsum.py`: that, by what it is for.
- `bench.sh OUT N [SWITCH OPTIONS]`: datagrams alone, through FGX's stack and with
  SO_DIRECT, timed and compared. `netbench.c` wants a place in FGX as
  `src/userland/netbench/` and a row in its `tools/ninja/manifest.json`.
- `peer.sh`: the desktop end alone; two of them play each other.
- `two.sh TAG OUT TICKS`: two IIgses, against each other.
- `GUEST=TYR_ASK=60:P_P,160:X_X`: the IIgs's player pauses at tick 60 and
  opens the menu at 160; `PEER=` for the other. The keys are `trace_pilot.c`'s.
  `TYR_ARMOR=1` for both lives to the end of a level.
- `hw/`: the same on a real IIgs: `nettest` for its disk, as `/root/nettest`, and
  `mac-nettest.sh` for the other end, beside a `build_desktop.sh` build named
  `tyrian-test`. `cost.py` and `same.py` read what they leave.
