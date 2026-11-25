# Network play tests

Network play (`src/server.c`, `src/client.c`, `src/objectsio.c`) runs
over STinG (`src/stdl/sock.c`). These tests run two machines in Hatari
with MD/Net's emulated cartridge (EmuMD), from a checkout of md-net
beside this one (`MDNET=` elsewhere): each gets a copy of md-net's
`build/hdd`, which carries STinG set up for the cartridge, and sees
this computer as 10.0.2.2.

The host's emulator forwards UDP 12345 (where players join) and
23000-23003 (each joiner's own port on the host) from this computer to
itself, so a joiner reaches the host at 10.0.2.2. A joiner's own ports
need nothing: its replies come back through its emulator's address
translation, which is why the host answers the port a joiner's
datagrams come from rather than the one it names.

## NETPROBE.TOS

The transport alone, in upstream's handshake's shape: a first packet
to port 12345, a port of its own on the server in reply, then 50
timed round trips. `NETPROBE.CFG` beside it says `server` or
`client A.B.C.D`. Two STEs, 2026-11-24: 50 round trips, none lost,
65ms mean and 100ms worst, through both emulators' translation.

## net2.sh and KOULNETT.TOS

`net2.sh` starts two machines and drives them from a script (its header
has the commands). Keys injected into a menu that moves while a key is
held are dropped or doubled when two emulators share a computer, so
`KOULNETT.TOS` (`make -f Makefile.atari dist/KOULNETT.TOS`) drives its
menus from `KOULNET.CFG`: `host N` hosts and starts once N players have
said READY, `join` joins the address in `KOULES.LEV` and says READY. It
also logs each control message the host receives.

    CFGA="host 1" CFGB="join" LEVA=5,1 tests/net/net2.sh \
      dist/KOULNETT.TOS dist/KOULNETT.TOS "sleep 28
    a key 0x39 0.3
    b key 0x39 0.3
    sleep 20
    a shot
    b shot
    b hold 0x48 1
    a shot
    b shot"

Space skips the start-up story, which otherwise holds both machines.
Screenshots land in `out/shots_a` and `out/shots_b`, the consoles in
`out/a.log` and `out/b.log`.
