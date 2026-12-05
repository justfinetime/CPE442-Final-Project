// Exercise the actual implementations on generated images and a video frame.
#define main reference_main
#define checksum reference_checksum
#include "sobel_filter_old.cpp"
#undef main
#undef checksum
#define main pipeline_main
#define checksum pipeline_checksum
#include "sobel_filter_pipeline.cpp"
#undef main
#undef checksum
#define main bands_main
#define checksum bands_checksum
#define getGray bands_getGray
#define WorkerContext BandsWorkerContext
#define processBand bands_processBand
#define parallelPipeline bands_parallelPipeline
#include "sobel_filter_bands.cpp"
#undef main
#undef checksum
#undef getGray
#undef WorkerContext
#undef processBand
#undef parallelPipeline
#define main combined_main
#define checksum combined_checksum
#define getGray combined_getGray
#define WorkerContext CombinedWorkerContext
#define processBand combined_processBand
#define parallelPipeline combined_parallelPipeline
#include "sobel_filter_combined.cpp"
#undef main
#undef checksum
#undef getGray
#undef WorkerContext
#undef processBand
#undef parallelPipeline

#ifndef SOBEL_NO_TEST_MAIN
static bool check(const cv::Mat& frame, const char* name) {
    cv::Mat reference = cv::Mat::zeros(frame.size(), CV_8UC1);
    sobelReference(frame, reference);
    auto validate = [&](const char* version, int threads, const cv::Mat& actual) {
        cv::Mat difference;
        cv::absdiff(reference, actual, difference);
        double maxDiff;
        cv::minMaxLoc(difference, nullptr, &maxDiff);
        int different = cv::countNonZero(difference);
        std::printf("%s %s threads=%d reference=%llu actual=%llu different=%d max_diff=%.0f\n",
                    name, version, threads, (unsigned long long)reference_checksum(reference),
                    (unsigned long long)reference_checksum(actual), different, maxDiff);
        if (different) {
            std::vector<cv::Point> locations;
            cv::findNonZero(difference, locations);
            std::fprintf(stderr, "First mismatch at x=%d y=%d\n", locations[0].x, locations[0].y);
        }
        return different == 0 && reference_checksum(reference) == reference_checksum(actual);
    };
    bool passed = true;
    cv::Mat output = cv::Mat::zeros(frame.size(), CV_8UC1);
    std::vector<uchar> rows(static_cast<size_t>(frame.cols) * 3);
    streamingSobel(frame, output, rows);
    passed &= validate("pipeline", 1, output);
    for (int requested : {1, 2, 4, 8}) {
        int count = std::min(requested, frame.rows - 2);
        int outputRows = frame.rows - 2;
        std::vector<BandsWorkerContext> bands(count);
        std::vector<CombinedWorkerContext> combined(count);
        for (int i = 0; i < count; ++i) {
            int start = 1 + i * outputRows / count;
            int end = 1 + (i + 1) * outputRows / count;
            bands[i].outputStart = combined[i].outputStart = start;
            bands[i].outputEnd = combined[i].outputEnd = end;
            bands[i].grayStart = combined[i].grayStart = start - 1;
            bands[i].grayRows.resize(static_cast<size_t>(end + 1 - (start - 1)) * frame.cols);
            combined[i].grayRows.resize(static_cast<size_t>(3) * frame.cols);
        }
        output.setTo(0);
        bands_parallelPipeline(frame, output, bands);
        passed &= validate("bands", count, output);
        output.setTo(0);
        combined_parallelPipeline(frame, output, combined);
        passed &= validate("combined", count, output);
    }
    return passed;
}

int main(int argc, char** argv) {
    bool passed = true;
    cv::RNG random(442);
    for (const auto& size : {cv::Size(3, 3), cv::Size(4, 5), cv::Size(7, 11), cv::Size(13, 4), cv::Size(32, 19)}) {
        cv::Mat frame(size, CV_8UC3);
        random.fill(frame, cv::RNG::UNIFORM, 0, 256);
        std::string name = std::to_string(size.width) + "x" + std::to_string(size.height);
        passed &= check(frame, name.c_str());
    }
    cv::Mat constant(8, 9, CV_8UC3, cv::Scalar(128, 128, 128));
    passed &= check(constant, "constant");
    if (argc > 3) {
        std::fprintf(stderr, "Usage: %s [video_path [frame_number]]\n", argv[0]);
        return 1;
    }
    if (argc > 1) {
        long inputFrame = 1000;
        if (argc == 3) {
            char* end = nullptr;
            errno = 0;
            inputFrame = std::strtol(argv[2], &end, 10);
            if (errno != 0 || end == argv[2] || *end != '\0' || inputFrame < 0 || inputFrame > INT_MAX) {
                std::fprintf(stderr, "Frame number must be a non-negative integer\n");
                return 1;
            }
        }
        cv::VideoCapture video(argv[1]);
        cv::Mat frame;
        if (!video.isOpened() || !video.set(cv::CAP_PROP_POS_FRAMES, inputFrame) ||
            !video.read(frame) || frame.empty() || frame.type() != CV_8UC3) {
            std::fprintf(stderr, "Could not read BGR video frame %ld from %s\n", inputFrame, argv[1]);
            return 1;
        }
        std::string name = "video-frame-" + std::to_string(inputFrame);
        passed &= check(frame, name.c_str());
    } else {
        std::fprintf(stderr, "Pass a video path to include an ordinary frame in the tests.\n");
    }
    std::puts(passed ? "PASS" : "FAIL");
    return passed ? 0 : 1;
}

#endif
