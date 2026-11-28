#!/usr/bin/env python3
"""Sampled native GTK review demo; held screenshots, no synthetic board rendering."""
import json
import pathlib
import subprocess

root = pathlib.Path(__file__).resolve().parent.parent
out = root / 'artifacts/review-ux'
source = out / 'native/mate-review'
names = ['review-pending-position.png', 'review-partial.png', 'review-white.png', 'review-black.png',
         'review-flipped.png', 'review-mate.png', 'review-return.png']
frames = [source / name for name in names]
if not all(frame.is_file() for frame in frames):
    raise SystemExit('Complete the native review smoke first')
listing = out / 'review-ux-sampled.frames.txt'
with listing.open('w') as stream:
    for frame in frames:
        quoted = str(frame).replace("'", "'\\''")
        stream.write(f"file '{quoted}'\nduration 2\n")
    stream.write(f"file '{frames[-1]}'\n")
video = out / 'review-ux-sampled.mp4'
subprocess.run(['ffmpeg', '-hide_banner', '-loglevel', 'error', '-y', '-threads', '2',
                '-f', 'concat', '-safe', '0', '-i', str(listing),
                '-an', '-filter_threads', '2', '-c:v', 'libx264', '-threads', '2', '-preset', 'fast',
                '-crf', '18', '-pix_fmt', 'yuv420p', '-r', '10', '-t', str(2 * len(frames)),
                '-movflags', '+faststart', str(video)], check=True)
(out / 'review-ux-sampled.json').write_text(json.dumps({
    'kind': 'sampled native GTK2/Xvfb screenshots held 2 seconds each',
    'continuous_capture': False, 'target_device_performance_claim': False,
    'frames': names
}, ensure_ascii=False, indent=2) + '\n')
print(video)
