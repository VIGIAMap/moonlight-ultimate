#pragma once

#include <QString>
#include <QVector>
#include <QtGlobal>

#include <algorithm>
#include <cmath>

namespace LuarStreamAdvisor {

enum class StreamProfile {
    LowLatency,
    Balanced,
    HighQuality,
    Custom
};

enum class HardwareProfile {
    LowPower,
    Balanced,
    HighPerformance,
    Custom
};

enum class VideoCodecFamily {
    None,
    H264,
    Hevc,
    Av1
};

enum class LinkQuality {
    Unknown,
    Excellent,
    Good,
    Fair,
    Poor
};

// Moonlight/Sunshine fixes STREAM_CONFIGURATION at LiStartConnection().
// Only LiRequestIdrFrame() exists in-band; mid-stream bitrate changes are not supported.
constexpr bool kProtocolSupportsInBandBitrateChange = false;

struct HardwareCapabilities {
    double totalRamGb = 0.0;
    int cpuThreads = 1;
    bool hasHardwareDecode = false;
    bool hasDiscreteGpu = false;
    bool onBattery = false;
};

struct CodecCapabilities {
    bool hostSupportsAv1 = false;
    bool hostSupportsHevc = false;
    bool hostSupportsH264 = true;
    bool clientSupportsAv1Hw = false;
    bool clientSupportsHevcHw = false;
    bool clientSupportsH264Hw = true;
    bool allowSoftwareFallback = true;
    int maxFailuresPerCodec = 2;
    int av1Failures = 0;
    int hevcFailures = 0;
    int h264Failures = 0;
};

struct StreamMetricsSample {
    double currentBitrateMbps = 0.0;
    double averageBitrateMbps = 0.0;
    double peakBitrateMbps = 0.0;
    double estimatedRttMs = 0.0;
    double estimatedRttVarianceMs = 0.0;
    double packetLossPercent = 0.0;
    double averageDecodeTimeMs = 0.0;
    double targetFrameTimeMs = 16.67;
};

struct AdaptiveBitrateConfig {
    double minBitrateMbps = 2.0;
    double maxBitrateMbps = 150.0;
    double safetyMarginRatio = 0.90;
    double downStepRatio = 0.20;
    double upStepRatio = 0.08;
    int degradeSamplesRequired = 2;
    int recoverSamplesRequired = 5;
    int cooldownSamples = 3;
};

struct AdaptiveBitrateState {
    double targetBitrateMbps = 10.0;
    int consecutiveDegradeSamples = 0;
    int consecutiveHealthySamples = 0;
    int cooldownRemaining = 0;
    bool degraded = false;
};

struct ProfilePreset {
    int width = 1280;
    int height = 720;
    int fps = 60;
    int bitrateKbps = 15000;
    bool framePacing = true;
    bool enableHdr = false;
};

inline QString streamProfileId(StreamProfile profile)
{
    switch (profile) {
    case StreamProfile::LowLatency:  return QStringLiteral("low_latency");
    case StreamProfile::Balanced:    return QStringLiteral("balanced");
    case StreamProfile::HighQuality: return QStringLiteral("high_quality");
    case StreamProfile::Custom:      return QStringLiteral("custom");
    }
    return QStringLiteral("balanced");
}

inline QString hardwareProfileId(HardwareProfile profile)
{
    switch (profile) {
    case HardwareProfile::LowPower:        return QStringLiteral("low_power");
    case HardwareProfile::Balanced:        return QStringLiteral("balanced");
    case HardwareProfile::HighPerformance: return QStringLiteral("high_performance");
    case HardwareProfile::Custom:          return QStringLiteral("custom");
    }
    return QStringLiteral("balanced");
}

inline QString linkQualityId(LinkQuality quality)
{
    switch (quality) {
    case LinkQuality::Excellent: return QStringLiteral("excellent");
    case LinkQuality::Good:      return QStringLiteral("good");
    case LinkQuality::Fair:      return QStringLiteral("fair");
    case LinkQuality::Poor:      return QStringLiteral("poor");
    case LinkQuality::Unknown:   return QStringLiteral("unknown");
    }
    return QStringLiteral("unknown");
}

inline LinkQuality classifyLinkQuality(const StreamMetricsSample& sample, bool hasStats)
{
    if (!hasStats) {
        return LinkQuality::Unknown;
    }

    const bool hasLoss = std::isfinite(sample.packetLossPercent) && sample.packetLossPercent >= 0.0;
    const bool hasRtt = std::isfinite(sample.estimatedRttMs) && sample.estimatedRttMs >= 0.0;
    const bool hasJitter = std::isfinite(sample.estimatedRttVarianceMs) && sample.estimatedRttVarianceMs >= 0.0;
    const bool hasDecode = std::isfinite(sample.averageDecodeTimeMs) && sample.averageDecodeTimeMs >= 0.0 &&
                           std::isfinite(sample.targetFrameTimeMs) && sample.targetFrameTimeMs > 0.0;

    if (!hasLoss && !hasRtt && !hasJitter && !hasDecode) {
        return LinkQuality::Unknown;
    }

    if ((hasLoss && sample.packetLossPercent >= 3.0) ||
        (hasRtt && sample.estimatedRttMs >= 100.0) ||
        (hasJitter && sample.estimatedRttVarianceMs >= 25.0) ||
        (hasDecode && sample.averageDecodeTimeMs > sample.targetFrameTimeMs * 0.90)) {
        return LinkQuality::Poor;
    }

    if ((hasLoss && sample.packetLossPercent >= 1.0) ||
        (hasRtt && sample.estimatedRttMs >= 50.0) ||
        (hasJitter && sample.estimatedRttVarianceMs >= 12.0) ||
        (hasDecode && sample.averageDecodeTimeMs > sample.targetFrameTimeMs * 0.75)) {
        return LinkQuality::Fair;
    }

    if ((hasLoss && sample.packetLossPercent >= 0.25) ||
        (hasRtt && sample.estimatedRttMs >= 25.0) ||
        (hasJitter && sample.estimatedRttVarianceMs >= 6.0)) {
        return LinkQuality::Good;
    }

    return LinkQuality::Excellent;
}

inline HardwareProfile recommendHardwareProfile(const HardwareCapabilities& caps)
{
    if (caps.onBattery || !caps.hasHardwareDecode ||
        (caps.totalRamGb > 0.0 && caps.totalRamGb < 6.0) ||
        caps.cpuThreads <= 4) {
        return HardwareProfile::LowPower;
    }
    if (caps.hasDiscreteGpu && caps.totalRamGb >= 12.0 && caps.cpuThreads >= 8) {
        return HardwareProfile::HighPerformance;
    }
    return HardwareProfile::Balanced;
}

inline ProfilePreset buildPreset(StreamProfile profile,
                                 int maxDisplayWidth,
                                 int maxDisplayHeight,
                                 int maxDisplayHz)
{
    const int safeW = maxDisplayWidth > 0 ? maxDisplayWidth : 1920;
    const int safeH = maxDisplayHeight > 0 ? maxDisplayHeight : 1080;
    const int safeHz = maxDisplayHz > 0 ? maxDisplayHz : 60;

    ProfilePreset preset;
    if (profile == StreamProfile::LowLatency) {
        preset.width = (std::min)(safeW, 1920);
        preset.height = (std::min)(safeH, 1080);
        preset.fps = (std::min)(safeHz, 120);
        preset.bitrateKbps = (preset.height >= 1080) ? 20000 : 12000;
        preset.framePacing = false;
        preset.enableHdr = false;
    } else if (profile == StreamProfile::HighQuality) {
        preset.width = (std::min)(safeW, 3840);
        preset.height = (std::min)(safeH, 2160);
        preset.fps = (std::min)(safeHz, 120);
        preset.bitrateKbps = (preset.height >= 2160) ? 65000 : ((preset.height >= 1440) ? 40000 : 30000);
        preset.framePacing = true;
        preset.enableHdr = (preset.height >= 1080);
    } else {
        // Balanced (default)
        preset.width = (std::min)(safeW, 1920);
        preset.height = (std::min)(safeH, 1080);
        preset.fps = (std::min)(safeHz, 60);
        preset.bitrateKbps = (preset.height >= 1080) ? 18000 : 10000;
        preset.framePacing = true;
        preset.enableHdr = false;
    }
    return preset;
}

inline VideoCodecFamily selectBestCodec(const CodecCapabilities& caps)
{
    const int maxFail = (std::max)(1, caps.maxFailuresPerCodec);

    // Prefer hardware-accelerated intersection (host && client) in efficiency order.
    if (caps.hostSupportsAv1 && caps.clientSupportsAv1Hw && caps.av1Failures < maxFail) {
        return VideoCodecFamily::Av1;
    }
    if (caps.hostSupportsHevc && caps.clientSupportsHevcHw && caps.hevcFailures < maxFail) {
        return VideoCodecFamily::Hevc;
    }
    if (caps.hostSupportsH264 && caps.clientSupportsH264Hw && caps.h264Failures < maxFail) {
        return VideoCodecFamily::H264;
    }

    // Software fallback only when explicitly allowed and still within circuit-breaker limits.
    if (caps.allowSoftwareFallback) {
        if (caps.hostSupportsH264 && caps.h264Failures < maxFail) {
            return VideoCodecFamily::H264;
        }
        if (caps.hostSupportsHevc && caps.hevcFailures < maxFail) {
            return VideoCodecFamily::Hevc;
        }
        if (caps.hostSupportsAv1 && caps.av1Failures < maxFail) {
            return VideoCodecFamily::Av1;
        }
    }

    return VideoCodecFamily::None;
}

inline VideoCodecFamily selectNextFallbackCodec(VideoCodecFamily failedCodec, CodecCapabilities& caps)
{
    if (failedCodec == VideoCodecFamily::Av1) {
        caps.av1Failures = (std::max)(caps.av1Failures + 1, caps.maxFailuresPerCodec);
    } else if (failedCodec == VideoCodecFamily::Hevc) {
        caps.hevcFailures = (std::max)(caps.hevcFailures + 1, caps.maxFailuresPerCodec);
    } else if (failedCodec == VideoCodecFamily::H264) {
        caps.h264Failures = (std::max)(caps.h264Failures + 1, caps.maxFailuresPerCodec);
    }
    return selectBestCodec(caps);
}

inline double evaluateAdaptiveBitrate(const StreamMetricsSample& sample,
                                      const AdaptiveBitrateConfig& cfg,
                                      AdaptiveBitrateState& state)
{
    const double rawMin = std::isfinite(cfg.minBitrateMbps) ? cfg.minBitrateMbps : 2.0;
    const double minRate = (std::max)(0.5, rawMin);
    const double rawMax = std::isfinite(cfg.maxBitrateMbps) ? cfg.maxBitrateMbps : 150.0;
    const double maxRate = (std::max)(minRate, rawMax);
    const double rawTarget = std::isfinite(state.targetBitrateMbps) ? state.targetBitrateMbps : minRate;
    double currentTarget = std::clamp(rawTarget, minRate, maxRate);

    const bool hasLoss = std::isfinite(sample.packetLossPercent) && sample.packetLossPercent >= 0.0;
    const bool hasJitter = std::isfinite(sample.estimatedRttVarianceMs) && sample.estimatedRttVarianceMs >= 0.0;
    const bool hasRtt = std::isfinite(sample.estimatedRttMs) && sample.estimatedRttMs >= 0.0;
    const bool hasDecode = std::isfinite(sample.averageDecodeTimeMs) && sample.averageDecodeTimeMs >= 0.0 &&
                           std::isfinite(sample.targetFrameTimeMs) && sample.targetFrameTimeMs > 0.0;
    const bool hasAvgBitrate = std::isfinite(sample.averageBitrateMbps) && sample.averageBitrateMbps > minRate;

    if (!hasLoss && !hasJitter && !hasRtt && !hasDecode) {
        state.consecutiveDegradeSamples = 0;
        state.consecutiveHealthySamples = 0;
        state.targetBitrateMbps = currentTarget;
        return currentTarget;
    }

    const bool heavyLoss = hasLoss && sample.packetLossPercent >= 2.0;
    const bool jitterSpike = hasJitter && sample.estimatedRttVarianceMs >= 18.0;
    const bool rttSpike = hasRtt && sample.estimatedRttMs >= 80.0;
    const bool decoderOverloaded = hasDecode && sample.averageDecodeTimeMs > sample.targetFrameTimeMs * 0.90;

    if (heavyLoss || jitterSpike || rttSpike || decoderOverloaded) {
        state.consecutiveDegradeSamples += 1;
        state.consecutiveHealthySamples = 0;

        if (state.consecutiveDegradeSamples >= (std::max)(1, cfg.degradeSamplesRequired)) {
            const double rawDown = std::isfinite(cfg.downStepRatio) ? cfg.downStepRatio : 0.20;
            const double reduction = std::clamp(rawDown, 0.05, 0.50);
            double next = currentTarget * (1.0 - reduction);
            if (hasAvgBitrate && heavyLoss) {
                const double rawMargin = std::isfinite(cfg.safetyMarginRatio) ? cfg.safetyMarginRatio : 0.90;
                next = (std::min)(next, sample.averageBitrateMbps * std::clamp(rawMargin, 0.50, 0.98));
            }
            currentTarget = std::clamp(next, minRate, maxRate);
            state.degraded = true;
            state.consecutiveDegradeSamples = 0;
            state.cooldownRemaining = (std::max)(0, cfg.cooldownSamples);
        }
    } else if ((!hasLoss || sample.packetLossPercent <= 0.25) &&
               (!hasJitter || sample.estimatedRttVarianceMs <= 8.0) &&
               (!hasRtt || sample.estimatedRttMs < 50.0) &&
               !decoderOverloaded) {
        state.consecutiveDegradeSamples = 0;
        if (state.cooldownRemaining > 0) {
            state.cooldownRemaining -= 1;
            state.consecutiveHealthySamples = 0;
        } else {
            state.consecutiveHealthySamples += 1;
            if (state.consecutiveHealthySamples >= (std::max)(1, cfg.recoverSamplesRequired)) {
                const double rawUp = std::isfinite(cfg.upStepRatio) ? cfg.upStepRatio : 0.08;
                const double increase = std::clamp(rawUp, 0.02, 0.25);
                currentTarget = std::clamp(currentTarget * (1.0 + increase), minRate, maxRate);
                if (currentTarget >= maxRate * 0.98) {
                    state.degraded = false;
                }
                state.consecutiveHealthySamples = 0;
            }
        }
    } else {
        // Hysteresis deadband: hold steady to avoid rapid bitrate oscillation.
        state.consecutiveDegradeSamples = 0;
        state.consecutiveHealthySamples = 0;
    }

    state.targetBitrateMbps = currentTarget;
    return currentTarget;
}

inline int computeReconnectBackoffMs(int attempt, int maxAttempts = 6)
{
    if (attempt < 0 || attempt >= maxAttempts) {
        return -1; // Stop reconnecting (anti-infinite-loop guard).
    }
    const int baseMs = 1000;
    const int clampedShift = (std::min)(attempt, 5);
    return (std::min)(15000, baseMs * (1 << clampedShift));
}

} // namespace LuarStreamAdvisor
