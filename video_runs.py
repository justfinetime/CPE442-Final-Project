#!/usr/bin/env python3
"""Run the full-video benchmark repeatedly with thermal checks."""
import argparse
import math
import pathlib
import statistics
import subprocess

import thermal

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--input', default='bbb_sunflower_2160p_60fps_normal.mp4')
parser.add_argument('--version', choices=('reference', 'pipeline', 'bands', 'combined'), required=True)
parser.add_argument('--threads', type=int, default=1)
parser.add_argument('--seconds', type=float, default=300)
parser.add_argument('--runs', type=int, default=5)
parser.add_argument('--output', default='video-measurements')
parser.add_argument('--max-temp', type=float, default=70)
parser.add_argument('--cooldown-interval', type=float, default=10)
args = parser.parse_args()
if args.runs < 5 or args.threads < 1 or (args.version in ('reference', 'pipeline') and args.threads != 1):
    parser.error('use at least five runs and a valid thread count for the chosen version')
if not math.isfinite(args.seconds) or args.seconds < 300:
    parser.error('--seconds must be at least 300 (the video may finish earlier)')
if not math.isfinite(args.max_temp) or not 0 < args.max_temp < 80:
    parser.error('--max-temp must be greater than 0 and below 80 °C')
if not math.isfinite(args.cooldown_interval) or args.cooldown_interval <= 0:
    parser.error('--cooldown-interval must be positive')
out = pathlib.Path(args.output)
out.mkdir(parents=True, exist_ok=True)
subprocess.run(['make', '-s', 'video_benchmark'], check=True)
thermal.configure(out, args.max_temp, args.cooldown_interval)
cmd = ['./video_benchmark', args.input, args.version, str(args.threads), str(args.seconds)]
fps = []
for n in range(1, args.runs + 1):
    def run():
        result = subprocess.run(cmd, text=True, capture_output=True)
        (out / f'run-{n}.txt').write_text('command: ' + ' '.join(cmd) + '\nstdout:\n' + result.stdout + '\nstderr:\n' + result.stderr + f'\nexit_status={result.returncode}\n')
        result.check_returncode()
        return result.stdout
    output = thermal.measured(f'video run {n}', run)
    print(output.strip(), flush=True)
    fields = dict(field.split('=', 1) for field in output.split() if '=' in field)
    fps.append(float(fields['end_to_end_fps']))
summary = f'end_to_end_fps median={statistics.median(fps):.3f} min={min(fps):.3f} max={max(fps):.3f}\n'
(out / 'summary.txt').write_text(summary)
print(summary, end='')
