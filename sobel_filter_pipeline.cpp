#include <opencv2/opencv.hpp>

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cerrno>
#include <climits>
#include <vector>

// Convert one row at a time, retaining exactly the arithmetic of the reference.
static void grayscaleRow(const cv::Mat& frame, int y, uchar* gray) {
    const cv::Vec3b* row = frame.ptr<cv::Vec3b>(y);
    for (int x = 0; x < frame.cols; ++x) {
        gray[x] = cv::saturate_cast<uchar>(
            row[x][0] * 0.0722f + row[x][1] * 0.7152f + row[x][2] * 0.2126f);
    }
}

// The buffers are allocated once and reused across benchmark iterations.
static void streamingSobel(const cv::Mat& frame, cv::Mat& output,
                           std::vector<uchar>& storage) {
    uchar* previous = storage.data();
    uchar* current = previous + frame.cols;
    uchar* next = current + frame.cols;
    grayscaleRow(frame, 0, previous);
    grayscaleRow(frame, 1, current);

    for (int y = 1; y < frame.rows - 1; ++y) {
        grayscaleRow(frame, y + 1, next);
        uchar* out = output.ptr<uchar>(y);
        for (int x = 1; x < frame.cols - 1; ++x) {
            const int gx = -previous[x - 1] + previous[x + 1] -
                           2 * current[x - 1] + 2 * current[x + 1] -
                           next[x - 1] + next[x + 1];
            const int gy = -previous[x - 1] - 2 * previous[x] - previous[x + 1] +
                           next[x - 1] + 2 * next[x] + next[x + 1];
            out[x] = cv::saturate_cast<uchar>(std::sqrt(gx * gx + gy * gy));
        }
        uchar* recycled = previous;
        previous = current;
        current = next;
        next = recycled;
    }
}

static std::uint64_t checksum(const cv::Mat& image) {
    std::uint64_t hash = 14695981039346656037ULL;
    for (int y = 0; y < image.rows; ++y) {
        const uchar* row = image.ptr<uchar>(y);
        for (int x = 0; x < image.cols; ++x) {
            hash = (hash ^ row[x]) * 1099511628211ULL;
        }
    }
    return hash;
}

int main(int argc, char** argv) {
    const char* input = nullptr;
    const char* outputPath = nullptr;
    long iterations = 0, frameNumber = 0;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--input") == 0 && i + 1 < argc) {
            input = argv[++i];
        } else if (std::strcmp(argv[i], "--output") == 0 && i + 1 < argc) {
            outputPath = argv[++i];
        } else if ((std::strcmp(argv[i], "--iterations") == 0 ||
                    std::strcmp(argv[i], "--frame") == 0) && i + 1 < argc) {
            const bool isIterations = std::strcmp(argv[i], "--iterations") == 0;
            char* end = nullptr;
            const char* value = argv[++i];
            errno = 0;
            const long parsed = std::strtol(value, &end, 10);
            if (errno || end == value || *end || parsed > INT_MAX ||
                parsed < (isIterations ? 1 : 0)) {
                std::fprintf(stderr, "Invalid numeric argument: %s\n", value);
                return 1;
            }
            (isIterations ? iterations : frameNumber) = parsed;
        } else {
            std::fprintf(stderr, "Usage: %s --input video --iterations N [--frame N] [--output image.png]\n", argv[0]);
            return 1;
        }
    }
    if (!input || !iterations) {
        std::fprintf(stderr, "Usage: %s --input video --iterations N [--frame N] [--output image.png]\n", argv[0]);
        return 1;
    }

    cv::VideoCapture video(input);
    cv::Mat frame;
    if (!video.isOpened() || !video.set(cv::CAP_PROP_POS_FRAMES, frameNumber) ||
        !video.read(frame) || frame.empty()) {
        std::fprintf(stderr, "Could not load frame %ld from %s\n", frameNumber, input);
        return 1;
    }
    if (frame.type() != CV_8UC3 || frame.rows < 3 || frame.cols < 3) {
        std::fprintf(stderr, "Input must contain a BGR frame at least 3 by 3 pixels\n");
        return 1;
    }
    cv::Mat output = cv::Mat::zeros(frame.size(), CV_8UC1);
    std::vector<uchar> rows(static_cast<size_t>(frame.cols) * 3);
    const auto start = std::chrono::steady_clock::now();
    for (long i = 0; i < iterations; ++i) streamingSobel(frame, output, rows);
    const auto end = std::chrono::steady_clock::now();
    const double milliseconds = std::chrono::duration<double, std::milli>(end - start).count();
    if (outputPath && !cv::imwrite(outputPath, output)) {
        std::fprintf(stderr, "Could not write %s\n", outputPath);
        return 1;
    }
    std::printf("configuration=streaming threads=1 frame=%ld iterations=%ld checksum=%llu ms_per_frame=%.3f\n",
                frameNumber, iterations, static_cast<unsigned long long>(checksum(output)),
                milliseconds / iterations);
    return 0;
}
