#!/usr/bin/python3
"""Kill the real controller owner externally after it reports a durable move."""
import os, selectors, signal, subprocess, sys, tempfile
binary, fixture = sys.argv[1:]
for scenario in ('local', 'human-thinking', 'bot-reply', 'completed'):
    with tempfile.TemporaryDirectory(prefix='machess-crash-') as directory:
        engine=os.path.join(directory, 'uci-slow')
        os.symlink(fixture, engine)
        state=os.path.join(directory, 'state')
        args=[binary, 'worker', scenario, state, engine]
        child=subprocess.Popen(args, stdout=subprocess.PIPE, text=True)
        try:
            selector=selectors.DefaultSelector()
            selector.register(child.stdout, selectors.EVENT_READ)
            assert selector.select(8), 'worker deadline'
            assert child.stdout.readline().strip()=='SAVED', 'durable move signal'
            child.kill()
            assert child.wait(timeout=3)==-signal.SIGKILL
            subprocess.run([binary, 'verify', scenario, state, engine], check=True, timeout=8)
        finally:
            if child.poll() is None:
                child.kill()
            child.wait()
