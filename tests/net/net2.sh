#!/bin/bash
# Two Ataris with MD/Net in Hatari (EmuMD, from md-net's tree): A hosts,
# B joins at 10.0.2.2 - this computer, as the emulators see it - which
# A's UDP forwards take to A. tests/net/README.md says more.
#
#   tests/net/net2.sh PROG_A PROG_B SCRIPT
#
# SCRIPT is a line a command: "sleep N", "wait a|b|c TEXT" (in that
# machine's console log, which Hatari writes late: prefer sleeps), or
# "a CMD" (b, c) with CMD one of down, up, enter, esc, key HEX [SECS],
# hold HEX SECS (ST scancodes) or shot. Environment: PC, a third
# machine's program (a second joiner); CFGA/CFGB/CFGC, a KOULNET.CFG
# line for KOULNETT.TOS; LEVA, A's maxlevel,lastlevel; NRA, A's
# players; MA/MB/MC, the machines (ste); TOSA/TOSB/TOSC, their TOS
# images; LATEA/LATEB/LATEC, more Hatari options; TMO, seconds before
# they are stopped; OUT, where it all goes; MDNET, md-net's tree.
set -u
SP=${OUT:-$(cd "$(dirname "$0")" && pwd)/out}
mkdir -p $SP
MDNET=${MDNET:-$(cd "$(dirname "$0")/../../.." && pwd)/md-net}
MDFW=$MDNET/emu/emumd/tools/mdfw
FW=$MDNET/build/md-net.mdfw
PA=$1; PB=$2; SCRIPT=$3
NODES="a b${PC:+ c}"
pkill -f "harddrive $SP/[abc] " 2>/dev/null; sleep 1
for r in a b c; do
  rm -rf $SP/$r $SP/shots_$r $SP/$r.fifo $SP/$r.log $SP/$r.out
done
for r in $NODES; do
  cp -R $MDNET/build/hdd $SP/$r
  cp $(dirname "$0")/../../dist/*.WAV $SP/$r/
  mkdir -p $SP/shots_$r
done
cp "$PA" $SP/a/KOULES.TOS
cp "$PB" $SP/b/KOULES.TOS
[ -n "${PC:-}" ] && cp "$PC" $SP/c/KOULES.TOS
# the joiners remember the host's address (KOULES.LEV: five big-endian
# ints - maxlevel, lastlevel, players, plan, difficulty - then it)
python3 -c "
import struct
for r in '$NODES'.split():
    lev = '${LEVA:-0,0},${NRA:-1}' if r == 'a' else '0,0,1'
    addr = b'' if r == 'a' else b'10.0.2.2'
    v = [int(x) for x in lev.split(',')] + [0, 2]
    open('$SP/%s/KOULES.LEV' % r, 'wb').write(struct.pack('>5i', *v) + addr.ljust(16, b'\\0'))
"
for r in $NODES; do
  eval cfg=\${CFG$(echo $r | tr abc ABC):-}
  [ -n "$cfg" ] && printf '%s\r\n' "$cfg" > $SP/$r/KOULNET.CFG
done
FWD=udp:12345:12345,udp:23000:23000,udp:23001:23001,udp:23002:23002,udp:23003:23003
cd $MDNET
PIDS=
for r in $NODES; do
  R=$(echo $r | tr abc ABC)
  eval mach=\${M$R:-ste} late=\${LATE$R:-} tos=\${TOS$R:-}
  fwd=; [ $r = a ] && fwd="-O wifi_forward=$FWD"
  $MDFW run $FW --machine $mach ${tos:+--tos $tos} --headless --frames 200000 \
    --timeout ${TMO:-300} --harddrive $SP/$r --log $SP/$r.log $fwd -- --vdi off \
    --fast-forward off --conout 2 --cmd-fifo $SP/$r.fifo \
    --screenshot-dir $SP/shots_$r --screenshot-format png $late \
    --auto 'C:\KOULES.TOS' > $SP/$r.out 2>&1 &
  PIDS="$PIDS $!"
done
for i in $(seq 1 100); do
  n=0; for r in $NODES; do [ -p $SP/$r.fifo ] || n=1; done
  [ $n = 0 ] && break; sleep 0.2
done
ev() { echo "$2" > $SP/$1.fifo; }
press() { ev $1 "hatari-event keydown $2"; sleep ${3:-0.15}; ev $1 "hatari-event keyup $2"; sleep 0.5; }
while IFS= read -r line; do
  set -- $line
  [ $# -eq 0 ] && continue
  case $1 in
    sleep) sleep $2 ;;
    wait) w=$2; shift 2
          for i in $(seq 1 240); do grep -aq "$*" $SP/$w.log && break; sleep 0.5; done
          grep -aq "$*" $SP/$w.log || echo "net2: no '$*' from $w" ;;
    a|b|c) m=$1; shift
         case $1 in
           down) press $m 0x50 ;;
           up) press $m 0x48 ;;
           enter) press $m 0x1c 0.25 ;;
           esc) press $m 0x01 0.25 ;;
           key) press $m $2 ${3:-0.12} ;;
           hold) ev $m "hatari-event keydown $2"; sleep $3; ev $m "hatari-event keyup $2" ;;
           shot) ev $m "hatari-shortcut screenshot"; sleep 0.3 ;;
         esac ;;
  esac
done <<< "$SCRIPT"
sleep 1
kill $PIDS 2>/dev/null; sleep 2; pkill -9 -f "harddrive $SP/[abc] " 2>/dev/null
