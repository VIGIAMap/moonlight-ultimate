#include "bandwidth.h"

#include <algorithm>
#include <cstdint>

using namespace std::chrono;

BandwidthTracker::BandwidthTracker(uint32_t windowSeconds, uint32_t bucketIntervalMs)
  : windowSeconds(seconds(windowSeconds)),
    bucketIntervalMs(bucketIntervalMs == 0 ? 250 : bucketIntervalMs)
{
    // Round up so short windows still have at least one bucket. The previous
    // floor division could produce zero buckets when windowSeconds was shorter
    // than bucketIntervalMs, leading to modulo-by-zero in updateBucket().
    const std::uint64_t windowMs = static_cast<std::uint64_t>(windowSeconds) * 1000;
    const std::uint64_t intervalMs = static_cast<std::uint64_t>(this->bucketIntervalMs);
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
    const auto currentBucketStart = steady_clock::time_point(
        milliseconds(ms.count() - (ms.count() % bucketIntervalMs)));
    int currentIndex = (ms.count() / bucketIntervalMs) % bucketCount;
    int maxBuckets = std::max(1u, bucketCount / 4);
    size_t totalBytes = 0;
    steady_clock::time_point oldestBucket = now;

    // Skip the in-progress bucket. Count only the newest completed buckets;
    // otherwise the current bucket consumes one slot and shortens the sample.
    for (int i = 1; i <= maxBuckets; i++) {
        int idx = (currentIndex - i + bucketCount) % bucketCount;
        const Bucket &bucket = buckets[idx];
        if (isValid(bucket, now) && (now - bucket.start >= milliseconds(bucketIntervalMs))) {
            totalBytes += bucket.bytes;
            if (bucket.start < oldestBucket) {
                oldestBucket = bucket.start;
            }
        }
    }

    // The sample ends at the start of the in-progress bucket, not at "now".
    // Using now would include a partial interval in the denominator even though
    // its bytes are intentionally excluded from the numerator.
    double elapsed = duration<double>(currentBucketStart - oldestBucket).count();
    if (elapsed <= 0.0) {
        return 0.0;
    }

    return totalBytes * 8.0 / 1000000.0 / elapsed;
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
    return bucket.bytes * 8.0 / 1000000.0 / (bucketIntervalMs / 1000.0);
}

// Check if a bucket's data is still valid (within the window)
inline bool BandwidthTracker::isValid(const Bucket &bucket, steady_clock::time_point now) const {
    return (now - bucket.start) <= windowSeconds;
}

void BandwidthTracker::updateBucket(size_t bytes, steady_clock::time_point now) {
    auto ms          = duration_cast<milliseconds>(now.time_since_epoch()).count();
    int bucketIndex  = (ms / bucketIntervalMs) % bucketCount;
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
        bucket.bytes += bytes;
    }
}
