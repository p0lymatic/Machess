#!/usr/bin/python3
# Deterministic subprocess fixtures, never used as the shipped opponent.
import os, sys, time
mode=os.path.basename(sys.argv[0]).split('-')[-1]
for line in sys.stdin:
    line=line.strip()
    if line=='uci':
        if mode=='timeout': continue
        if mode=='crash': sys.exit(3)
        print('id name Fixture UCI',flush=True)
        if mode!='unsupported':
            print('option name Skill Level type spin default 10 min 2 max 18')
            print('option name Threads type spin default 1 min 1 max 16')
            print('option name Hash type spin default 16 min 1 max 256')
            print('option name Ponder type check default false')
            print('option name UCI_LimitStrength type check default false')
        print('uciok',flush=True)
    elif line=='isready': print('readyok',flush=True)
    elif line.startswith('go '):
        if mode=='searchtimeout': continue
        if mode=='flood':
            sys.stdout.write('x'*70000);sys.stdout.flush();continue
        if mode=='stderr': sys.stderr.write('x'*100000);sys.stderr.flush()
        if mode=='slow': time.sleep(.5)
        reply={'illegal':'e2e5','none':'(none)','zero':'0000'}.get(mode,'e2e4')
        sys.stdout.write('best');sys.stdout.flush();time.sleep(.01)
        print('move '+reply,flush=True)
    elif line=='quit': sys.exit(0)
