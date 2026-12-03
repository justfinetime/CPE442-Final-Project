// Reuse the same processing functions exercised by correctness_tests.
#define SOBEL_NO_TEST_MAIN
#include "correctness_tests.cpp"
#include <string>

int main(int argc, char** argv) {
    if (argc < 3 || argc > 5) {
        std::fprintf(stderr, "Usage: %s video reference|pipeline|bands|combined [threads] [seconds]\n", argv[0]);
        return 1;
    }
    const std::string mode = argv[2];
    if (mode != "reference" && mode != "pipeline" && mode != "bands" && mode != "combined") {
        std::fprintf(stderr, "Unknown version\n"); return 1;
    }
    char* end = nullptr;
    long threads = argc > 3 ? std::strtol(argv[3], &end, 10) : 1;
    if (argc > 3 && (end == argv[3] || *end || threads < 1 || threads > 1024)) {
        std::fprintf(stderr, "Invalid thread count\n"); return 1;
    }
    double seconds = argc > 4 ? std::strtod(argv[4], &end) : 300.0;
    if (argc > 4 && (end == argv[4] || *end || !std::isfinite(seconds) || seconds <= 0)) {
        std::fprintf(stderr, "Invalid duration\n"); return 1;
    }
    if ((mode == "reference" || mode == "pipeline") && threads != 1) {
        std::fprintf(stderr, "This version uses one thread\n"); return 1;
    }
    cv::VideoCapture video(argv[1]);
    if (!video.isOpened()) { std::fprintf(stderr, "Could not open video\n"); return 1; }
    cv::Mat frame, output;
    std::vector<uchar> rows;
    std::vector<BandsWorkerContext> bands;
    std::vector<CombinedWorkerContext> combined;
    long frames = 0;
    double processing = 0;
    const auto start = std::chrono::steady_clock::now();
    while (video.read(frame)) {
        if (frame.type() != CV_8UC3 || frame.rows < 3 || frame.cols < 3) {
            std::fprintf(stderr, "Invalid frame\n"); return 1;
        }
        if (output.size() != frame.size()) {
            output = cv::Mat::zeros(frame.size(), CV_8UC1);
            rows.resize(static_cast<size_t>(3) * frame.cols);
            int count = std::min(static_cast<int>(threads), frame.rows - 2);
            bands.resize(count); combined.resize(count);
            for (int i = 0; i < count; ++i) {
                int first = 1 + i * (frame.rows - 2) / count;
                int last = 1 + (i + 1) * (frame.rows - 2) / count;
                bands[i].outputStart = combined[i].outputStart = first;
                bands[i].outputEnd = combined[i].outputEnd = last;
                bands[i].grayStart = combined[i].grayStart = first - 1;
                bands[i].grayRows.resize(static_cast<size_t>(last - first + 2) * frame.cols);
                combined[i].grayRows.resize(static_cast<size_t>(3) * frame.cols);
            }
        }
        const auto before = std::chrono::steady_clock::now();
        if (mode == "reference") sobelReference(frame, output);
        else if (mode == "pipeline") streamingSobel(frame, output, rows);
        else if (mode == "bands") bands_parallelPipeline(frame, output, bands);
        else combined_parallelPipeline(frame, output, combined);
        processing += std::chrono::duration<double>(std::chrono::steady_clock::now() - before).count();
        ++frames;
        if (std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() >= seconds) break;
    }
    double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    if (!frames) { std::fprintf(stderr, "No frames decoded\n"); return 1; }
    std::printf("version=%s threads=%zu frames=%ld elapsed_seconds=%.3f processing_seconds=%.3f processing_fps=%.3f end_to_end_fps=%.3f checksum=%llu\n",
        mode.c_str(), mode == "reference" || mode == "pipeline" ? size_t(1) : bands.size(), frames, elapsed,
        processing, frames / processing, frames / elapsed, (unsigned long long)reference_checksum(output));
    return 0;
}
