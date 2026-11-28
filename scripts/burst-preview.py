#!/usr/bin/env python3
"""Encode sampled native PNG captures with their observed file timestamps; no artwork/interpolation."""
import argparse
import json
import pathlib
import subprocess
import struct

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('source', type=pathlib.Path)
parser.add_argument('output', type=pathlib.Path)
args = parser.parse_args()
frames = sorted(args.source.glob('frame-*.png'))
if len(frames) < 3:
    raise SystemExit('Need at least three actual native capture frames')
args.output.parent.mkdir(parents=True, exist_ok=True)
entries = []
for i, frame in enumerate(frames):
    duration = ((frames[i + 1].stat().st_mtime_ns - frame.stat().st_mtime_ns) / 1e9
                if i + 1 < len(frames) else .15)
    entries.append((frame.resolve(), max(.01, duration)))
held = args.source / 'mate-held.png'
if held.is_file():
    # Bare-Xvfb expressive capture maps the app at (0,0). Keep its real result dialog.
    width, height = struct.unpack('>II', frames[0].read_bytes()[16:24])
    held_crop = args.output.with_suffix('.result.png')
    subprocess.run(['ffmpeg', '-hide_banner', '-loglevel', 'error', '-y', '-threads', '2',
                    '-i', str(held), '-vf', f'crop={width}:{height}:0:0',
                    '-frames:v', '1', '-threads', '2', '-update', '1', str(held_crop)], check=True)
    entries.append((held_crop.resolve(), .8))
static_board = args.source / 'mate-board.png'
if static_board.is_file():
    entries.append((static_board.resolve(), .8))
concat = args.output.with_suffix('.frames.txt')
with concat.open('w') as stream:
    for path, duration in entries:
        quoted = str(path).replace("'", "'\\''")
        stream.write(f"file '{quoted}'\nduration {duration:.6f}\n")
    stream.write(f"file '{entries[-1][0]}'\n")
subprocess.run(['ffmpeg', '-hide_banner', '-loglevel', 'error', '-y', '-threads', '2',
                '-f', 'concat', '-safe', '0', '-i', str(concat), '-an', '-c:v', 'libx264',
                '-threads', '2', '-preset', 'fast', '-crf', '18', '-pix_fmt', 'yuv420p',
                '-bf', '0', '-fps_mode', 'vfr', '-movflags', '+faststart', str(args.output)], check=True)
metadata = {'kind': 'sampled native GTK2/Xvfb capture; no target-device FPS claim',
            'timing': 'observed PNG timestamp differences; real result/root crop and restored board held 0.8s each',
            'frames': [{'file': str(p), 'duration_seconds': d} for p, d in entries]}
args.output.with_suffix('.json').write_text(json.dumps(metadata, ensure_ascii=False, indent=2) + '\n')
print(f'{args.output}: {len(frames)} native animation captures')
