"""Thermal gating and evidence shared by benchmark runners."""
import datetime
import json
import re
import subprocess
import time

thermal_path = None
max_temp = None
cooldown_interval = None

def configure(out, temperature, interval):
    global thermal_path, max_temp, cooldown_interval, baseline
    thermal_path = out / 'thermal.jsonl'
    max_temp = temperature
    cooldown_interval = interval
    baseline = None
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
        if before['temperature_c'] <= max_temp and before['temperature_c'] < 80 and not before['throttle_bits'] & 0xf and within_baseline:
            break
        print(f'Waiting for temperature <= {max_temp}°C, within 5°C of baseline, and no current throttling...', flush=True)
        time.sleep(cooldown_interval)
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

