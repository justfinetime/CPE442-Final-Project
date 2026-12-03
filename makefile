CXX := g++
WARNINGS := -Wall -Wextra
OPENCV_CFLAGS := $(shell pkg-config --cflags opencv4)
OPENCV_LIBS := $(shell pkg-config --libs opencv4)

all: sobel_original sobel_pipeline sobel_bands sobel_combined

sobel_original: sobel_filter_old.cpp
	$(CXX) $(WARNINGS) -O3 $(OPENCV_CFLAGS) $< -o $@ $(OPENCV_LIBS)

sobel_pipeline: sobel_filter_pipeline.cpp
	$(CXX) $(WARNINGS) -O3 $(OPENCV_CFLAGS) $< -o $@ $(OPENCV_LIBS)

sobel_bands: sobel_filter_bands.cpp
	$(CXX) $(WARNINGS) -O3 -pthread $(OPENCV_CFLAGS) $< -o $@ $(OPENCV_LIBS)

sobel_combined: sobel_filter_combined.cpp
	$(CXX) $(WARNINGS) -O3 -pthread $(OPENCV_CFLAGS) $< -o $@ $(OPENCV_LIBS)

clean:
	rm -f sobel_original sobel_optimized sobel_pipeline sobel_bands sobel_combined correctness_tests video_benchmark

.PHONY: all clean test

correctness_tests: correctness_tests.cpp sobel_filter_old.cpp sobel_filter_pipeline.cpp sobel_filter_bands.cpp sobel_filter_combined.cpp
	$(CXX) $(WARNINGS) -O3 -pthread $(OPENCV_CFLAGS) $< -o $@ $(OPENCV_LIBS)

test: correctness_tests
	./correctness_tests bbb_sunflower_2160p_60fps_normal.mp4

video_benchmark: video_benchmark.cpp correctness_tests.cpp sobel_filter_old.cpp sobel_filter_pipeline.cpp sobel_filter_bands.cpp sobel_filter_combined.cpp
	$(CXX) $(WARNINGS) -O3 -pthread $(OPENCV_CFLAGS) $< -o $@ $(OPENCV_LIBS)
