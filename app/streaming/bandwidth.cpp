#include "bandwidth.h"

#include <algorithm>
#include <cstdint>
#include <limits>

using namespace std::chrono;

BandwidthTracker::BandwidthTracker(uint32_t windowSeconds, uint32_t bucketIntervalMs)
  : windowSeconds(seconds(windowSeconds)),
    bucketIntervalMs(bucketIntervalMs == 0 ? 250 : bucketIntervalMs)
{
    // Round up so short windows still have at least one bucket. The previous
    // floor division could produce zero buckets when windowSeconds was shorter
    // than bucketIntervalMs, leading to modulo-by-zero in updateBucket().
    const std::uint64_t windowMs = static_cast<std::uint64_t>(windowSeconds) * 1000;
    constexpr std::uint32_t MAX_BUCKET_COUNT = 4096;

    // A bucket cannot be longer than a non-empty tracking window: otherwise
    // no bucket could ever complete while it is still considered valid.
    if (windowMs > 0 && this->bucketIntervalMs > windowMs) {
        this->bucketIntervalMs = static_cast<std::uint32_t>(windowMs);
    }

    // Keep memory use bounded even when callers provide unusually large
    // windows or very small bucket intervals. Widen the interval as needed
    // rather than allocating an unbounded number of buckets.
    const std::uint64_t minimumIntervalMs =
        (windowMs + MAX_BUCKET_COUNT - 1) / MAX_BUCKET_COUNT;
    if (minimumIntervalMs > static_cast<std::uint64_t>(this->bucketIntervalMs)) {
        this->bucketIntervalMs = static_cast<std::uint32_t>(minimumIntervalMs);
    }

    const std::uint64_t intervalMs = this->bucketIntervalMs;
    bucketCount = static_cast<std::uint32_t>(std::max<std::uint64_t>(
        1, (windowMs + intervalMs - 1) / intervalMs));
    buckets.resize(bucketCount);
}

// Add bytes recorded at the current time.
void BandwidthTracker::AddBytes(size_t bytes) {
    std::lock_guard<std::mutex> lock(mtx);
    auto now = steady_clock::now();
    updateBucket(bytes, now);
}

// We don't want to average the entire window used for peak,
// so average only the newest 25% of complete buckets
double BandwidthTracker::GetAverageMbps() {
    std::lock_guard<std::mutex> lock(mtx);
    auto now = steady_clock::now();
    auto ms = duration_cast<milliseconds>(now.time_since_epoch());
    const std::uint32_t currentIndex = static_cast<std::uint32_t>(
        (ms.count() / bucketIntervalMs) % bucketCount);
    const std::uint32_t maxBuckets = std::max(1u, bucketCount / 4);
    long double totalBytes = 0.0L;
    bool hasCompletedBucket = false;

    // Skip the in-progress bucket. Count only the newest completed buckets;
    // otherwise the current bucket consumes one slot and shortens the sample.
    for (std::uint32_t i = 1; i <= maxBuckets; i++) {
        const std::uint32_t idx = (currentIndex + bucketCount - i) % bucketCount;
        const Bucket &bucket = buckets[idx];
        if (isValid(bucket, now) && (now - bucket.start >= milliseconds(bucketIntervalMs))) {
            totalBytes += static_cast<long double>(bucket.bytes);
            hasCompletedBucket = true;
        }
    }

    // Use the full target sample duration, including empty completed buckets.
    // Otherwise startup or intermittent traffic would be averaged only over
    // the time since the first populated bucket and appear artificially high.
    if (!hasCompletedBucket) {
        return 0.0;
    }

    const double elapsed = (static_cast<double>(maxBuckets) * bucketIntervalMs) / 1000.0;
    return static_cast<double>(totalBytes * 8.0L / 1000000.0L / static_cast<long double>(elapsed));
}

double BandwidthTracker::GetPeakMbps() {
    std::lock_guard<std::mutex> lock(mtx);
    auto now = steady_clock::now();
    double peak = 0.0;
    for (const auto& bucket : buckets) {
        // A partially filled bucket would be divided by the full interval in
        // getBucketMbps(), systematically understating its observed rate.
        // Compare only completed intervals so peak and average use consistent
        // sampling semantics.
        if (isValid(bucket, now) &&
                (now - bucket.start >= milliseconds(bucketIntervalMs))) {
            double throughput = getBucketMbps(bucket);
            if (throughput > peak) {
                peak = throughput;
            }
        }
    }
    return peak;
}

unsigned int BandwidthTracker::GetWindowSeconds() {
    return (unsigned int)windowSeconds.count();
}

/// private methods

inline double BandwidthTracker::getBucketMbps(const Bucket &bucket) const {
    return static_cast<double>(bucket.bytes) * 8.0 / 1000000.0 / (bucketIntervalMs / 1000.0);
}

// Check if a bucket's data is still valid (within the window)
inline bool BandwidthTracker::isValid(const Bucket &bucket, steady_clock::time_point now) const {
    return (now - bucket.start) <= windowSeconds;
}

void BandwidthTracker::updateBucket(size_t bytes, steady_clock::time_point now) {
    auto ms          = duration_cast<milliseconds>(now.time_since_epoch()).count();
    const std::uint32_t bucketIndex = static_cast<std::uint32_t>(
        (ms / bucketIntervalMs) % bucketCount);
    auto aligned_ms  = ms - (ms % bucketIntervalMs);
    auto bucketStart = steady_clock::time_point(milliseconds(aligned_ms));

    Bucket &bucket = buckets[bucketIndex];

    if (now - bucket.start > windowSeconds) {
        bucket.bytes = 0;
        bucket.start = bucketStart;
    }

    if (bucket.start != bucketStart) {
        bucket.bytes = bytes;
        bucket.start = bucketStart;
    }
    else {
        // Saturate instead of allowing an adversarial or corrupted byte count to wrap.\n        if (bytes > std::numeric_limits<size_t>::max() - bucket.bytes) {\n            bucket.bytes = std::numeric_limits<size_t>::max();\n        }\n        else {\n            bucket.bytes += bytes;\n        }
    }
}
