# CPE 4420 final project

The reference recalculates grayscale for each Sobel neighborhood. `sobel_filter_pipeline.cpp` converts each row once and reuses three grayscale rows. `sobel_filter_bands.cpp` uses independent grayscale bands with halo rows, and `sobel_filter_combined.cpp` combines bands and three-row streaming buffers. All set the output border to zero.

## Build and correctness

Requires C++ compiler, make, pkg-config, OpenCV 4, and Python 3. On the Raspberry Pi:

```sh
make all correctness_tests video_benchmark
make test
```

The test compares pixels and 64-bit FNV-1a checksums against the reference on generated small inputs and video frame 1000 by default, using 1, 2, 4 and 8 requested threads. Thread counts are capped to the number of interior rows. It reports the number of different pixels, maximum difference, and first location if there is a mismatch. Replace the video argument to test another ordinary input. Keep the test output with results.

## Fixed-frame benchmarks

```sh
python3 benchmark.py --input bbb_sunflower_2160p_60fps_normal.mp4 --perf
```

This runs correctness checks, a warm-up, and five timed runs for each design and thread count. It chooses one iteration count for all configurations based on the fastest warm-up, targeting at least three seconds of processing. Verify each recorded run exceeds two seconds; rerun if it does not. Record the command and compiler settings with results. The individual programs load before timing, and calculate the checksum and write any output afterward.

```sh
./sobel_original --input bbb_sunflower_2160p_60fps_normal.mp4 --iterations 200
./sobel_pipeline --input bbb_sunflower_2160p_60fps_normal.mp4 --iterations 200 --output pipeline.png
./sobel_bands --input bbb_sunflower_2160p_60fps_normal.mp4 --iterations 200 --threads 4
./sobel_combined --input bbb_sunflower_2160p_60fps_normal.mp4 --iterations 200 --threads 4
```

`--frame N` selects the video frame for both correctness checks and benchmarks (default: 1000, matching Lab 7). For a standalone correctness check, use `./correctness_tests video.mp4 N`. `--output` writes an inspectable image. The script saves raw results and a summary in `measurements/`; it never fabricates missing counters. `perf stat` measures the whole process, including loading and checksum, so use sufficiently long processing loops and explain that scope. The perf option collects cycles and instructions, cache references and misses, and task-clock in three separate runs per configuration. Inspect the raw perf files for unsupported events, permission errors, and multiplexing; record unavailable events and run supported events individually if needed. The script checks temperature and throttling before and immediately after each warm-up, timed run, and perf run. It waits until the temperature is at or below 70°C (change with `--max-temp 65`, for example), within 5°C of the first valid starting temperature, and no current throttling or power warning is active. Checks and readings are appended to `thermal.jsonl` in the output directory. A temperature of 80°C or above, a current warning, or a newly recorded past warning after a run stops the experiment; discard and repeat that run. `vcgencmd` must be available and working. Let the Pi idle for two minutes before starting, and keep clock and cooling conditions consistent. The threshold is a chosen starting condition, not a measured result.

## Video FPS

After choosing a design based on Pi results, run the full-resolution video until it completes or at least 300 seconds of elapsed time:

```sh
python3 video_runs.py --version combined --threads 4 --max-temp 70
```

Replace `combined` and `4` with the chosen version and thread count. This runs five video trials, each until 300 seconds have elapsed or the video ends, using the same thermal checks as the fixed-frame benchmark. It saves individual outputs, thermal readings, and the median and range of end-to-end FPS in `video-measurements/`. Each run reports both processing-only FPS and end-to-end FPS including decoding, plus the frame count, elapsed time and last-frame checksum. Record which FPS you report and how it was measured. The video run itself is separate from the repeated-frame experiments.

## Remaining submission

Collect Raspberry Pi results and raw counter output, select a final design and explain a rejected idea, then prepare the 4–6 page report, demonstration, and individual reflections. Document any AI assistance and verify generated code and analysis yourself.
