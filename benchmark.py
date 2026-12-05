#!/usr/bin/env python3
"""Collect repeated processing timings and optional perf counters on the target Pi."""
import argparse
import datetime
import json
import math
import pathlib
import re
import shutil
import statistics
import subprocess
import sys
import time

parser = argparse.ArgumentParser()
parser.add_argument('--input', default='bbb_sunflower_2160p_60fps_normal.mp4')
parser.add_argument('--frame', type=int, default=1000, help='video frame for correctness and benchmarks (default: 1000)')
parser.add_argument('--runs', type=int, default=5)
parser.add_argument('--output', default='measurements')
parser.add_argument('--perf', action='store_true', help='also run a separate perf stat command per configuration')
parser.add_argument('--max-temp', type=float, default=70.0, help='maximum starting temperature in °C (default: 70)')
parser.add_argument('--cooldown-interval', type=float, default=10.0, help='seconds between thermal checks (default: 10)')
args = parser.parse_args()
if args.runs < 5 or args.frame < 0:
    parser.error('use at least five runs and a non-negative frame')
if not math.isfinite(args.max_temp) or not 0 < args.max_temp < 80:
    parser.error('--max-temp must be greater than 0 and below 80 °C')
if not math.isfinite(args.cooldown_interval) or args.cooldown_interval <= 0:
    parser.error('--cooldown-interval must be positive')
out = pathlib.Path(args.output)
out.mkdir(parents=True, exist_ok=True)
subprocess.run(['make', '-s', 'all', 'correctness_tests'], check=True)
with (out / 'correctness.txt').open('w') as log:
    subprocess.run(['./correctness_tests', args.input, str(args.frame)], stdout=log, check=True)
thermal_path = out / 'thermal.jsonl'
# Append so a stopped or repeated experiment does not erase thermal evidence.
baseline = None

def thermal_reading():
    try:
        temp_output = subprocess.run(['vcgencmd', 'measure_temp'], text=True, capture_output=True, check=True).stdout.strip()
        throttle_output = subprocess.run(['vcgencmd', 'get_throttled'], text=True, capture_output=True, check=True).stdout.strip()
    except (OSError, subprocess.CalledProcessError) as exc:
        raise RuntimeError('Cannot read Raspberry Pi temperature and throttling with vcgencmd') from exc
    temp_match = re.fullmatch(r"temp=([0-9]+(?:\.[0-9]+)?)'C", temp_output)
    throttle_match = re.fullmatch(r'throttled=(0x[0-9a-fA-F]+)', throttle_output)
    if not temp_match or not throttle_match:
        raise RuntimeError(f'Invalid vcgencmd output: {temp_output!r}, {throttle_output!r}')
    return {'temperature_c': float(temp_match.group(1)), 'throttled': throttle_output,
            'throttle_bits': int(throttle_match.group(1), 16)}

def record_thermal(label, phase, reading):
    entry = {'timestamp': datetime.datetime.now().astimezone().isoformat(),
             'measurement': label, 'phase': phase, **reading}
    with thermal_path.open('a') as log:
        log.write(json.dumps(entry) + '\n')
    print(f"{label} {phase}: {reading['temperature_c']:.1f}°C {reading['throttled']}", flush=True)

def measured(label, action):
    global baseline
    while True:
        before = thermal_reading()
        record_thermal(label, 'check', before)
        within_baseline = baseline is None or abs(before['temperature_c'] - baseline) <= 5
        if before['temperature_c'] <= args.max_temp and before['temperature_c'] < 80 and not before['throttle_bits'] & 0xf and within_baseline:
            break
        print(f'Waiting for temperature <= {args.max_temp}°C, within 5°C of baseline, and no current throttling...', flush=True)
        time.sleep(args.cooldown_interval)
    if baseline is None:
        baseline = before['temperature_c']
        print(f'Thermal baseline: {baseline:.1f}°C', flush=True)
    record_thermal(label, 'before', before)
    try:
        result = action()
    finally:
        after = thermal_reading()
        record_thermal(label, 'after', after)
        if after['temperature_c'] >= 80 or after['throttle_bits'] & 0xf or (after['throttle_bits'] & 0xf0000 & ~before['throttle_bits']):
            raise RuntimeError(f'{label} invalid: temperature or throttling condition detected; discard and repeat the measurement')
    return result

configs = [('original', 1), ('pipeline', 1)] + [(v, n) for v in ('bands', 'combined') for n in (1, 2, 4, 8)]
def command(version, threads, iterations):
    cmd = ['./sobel_' + version, '--input', args.input, '--frame', str(args.frame), '--iterations', str(iterations)]
    if version in ('bands', 'combined'):
        cmd += ['--threads', str(threads)]
    return cmd
def run(cmd):
    p = subprocess.run(cmd, text=True, capture_output=True, check=True)
    match = re.search(r'ms_per_frame=([0-9.]+)', p.stdout)
    if not match or float(match.group(1)) <= 0:
        raise RuntimeError('Missing timing: ' + p.stdout)
    return p.stdout.strip(), float(match.group(1))
warmups = {}
for version, threads in configs:
    warmups[(version, threads)] = measured(f'{version}-{threads} warmup', lambda: run(command(version, threads, 3)))
# Use the same iteration count for every configuration, sized for the fastest.
iterations = max(3, int(3000 / min(ms for _, ms in warmups.values())) + 1)
results = []
for version, threads in configs:
    warm, _ = warmups[(version, threads)]
    lines = ['warmup: ' + warm, f'iterations: {iterations}']
    times = []
    for n in range(args.runs):
        text, ms = measured(f'{version}-{threads} run {n + 1}', lambda: run(command(version, threads, iterations)))
        lines.append(f'run {n + 1}: {text}')
        times.append(ms)
        if ms * iterations < 2000:
            print(f'WARNING: {version} {threads} run {n + 1} was under two seconds', file=sys.stderr)
    (out / f'{version}-{threads}.txt').write_text('\n'.join(lines) + '\n')
    results.append((version, threads, statistics.median(times), min(times), max(times)))
    print(lines[-1], flush=True)
    if args.perf and shutil.which('perf'):
        perf_cmd = ['perf', 'stat', '-e', 'cycles,instructions,task-clock,cache-references,cache-misses', '-o', str(out / f'perf-{version}-{threads}.txt'), '--'] + command(version, threads, iterations)
        p = measured(f'{version}-{threads} perf', lambda: subprocess.run(perf_cmd, text=True, capture_output=True))
        with (out / f'perf-{version}-{threads}.txt').open('a') as log:
            log.write('\nprogram output:\n' + p.stdout + '\nstderr:\n' + p.stderr + f'\nexit_status={p.returncode}\n')
        if p.returncode:
            print('perf failed; see output for permission or unsupported event details', file=sys.stderr)
base = results[0][2]
with (out / 'summary.csv').open('w') as f:
    f.write('version,threads,median_ms,min_ms,max_ms,speedup_vs_reference\n')
    for version, threads, median, low, high in results:
        f.write(f'{version},{threads},{median:.3f},{low:.3f},{high:.3f},{base / median:.3f}\n')
with (out / 'environment.txt').open('w') as f:
    f.write('date: ' + datetime.datetime.now().astimezone().isoformat() + '\n')
    for cmd in (['uname', '-a'], ['g++', '--version'], ['pkg-config', '--modversion', 'opencv4'], ['vcgencmd', 'measure_temp'], ['vcgencmd', 'get_throttled']):
        try:
            p = subprocess.run(cmd, text=True, capture_output=True)
            f.write('$ ' + ' '.join(cmd) + '\n' + p.stdout + p.stderr)
        except FileNotFoundError:
            f.write('$ ' + ' '.join(cmd) + '\nunavailable\n')
print('Saved results to', out)
