#pragma once

#include <cmath>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

namespace gpupixel {
class SourceRawData;
class SinkRawData;
class SinkRawYuv;
class BeautyFaceFilter;
class BrightnessFilter;
class ContrastFilter;
class SaturationFilter;
class ExposureFilter;
class WhiteBalanceFilter;
}

struct GpuPixelParams {
    bool enabled = false;
    float smoothing = 0.0f;
    float whitening = 0.0f;
    float sharpen = 0.0f;
    float brightness = 0.0f;
    float contrast = 1.0f;
    float saturation = 1.0f;
    float exposure = 0.0f;
    float temperature = 5000.0f;
    float tint = 0.0f;

    uint32_t activeFilterMask() const {
        if (!enabled) return 0;
        uint32_t m = 0;
        if (smoothing > 0.001f || whitening > 0.001f || sharpen > 0.001f) m |= (1u << 0);
        if (std::abs(brightness) > 0.001f) m |= (1u << 1);
        if (std::abs(contrast - 1.0f) > 0.001f) m |= (1u << 2);
        if (std::abs(saturation - 1.0f) > 0.001f) m |= (1u << 3);
        if (std::abs(exposure) > 0.001f) m |= (1u << 4);
        if (std::abs(temperature - 5000.0f) > 5.0f || std::abs(tint) > 0.5f) m |= (1u << 5);
        return m;
    }

    bool hasActiveEffect() const { return activeFilterMask() != 0; }

    bool operator==(const GpuPixelParams& o) const {
        return enabled == o.enabled &&
               std::abs(smoothing - o.smoothing) < 1e-4f &&
               std::abs(whitening - o.whitening) < 1e-4f &&
               std::abs(sharpen - o.sharpen) < 1e-4f &&
               std::abs(brightness - o.brightness) < 1e-4f &&
               std::abs(contrast - o.contrast) < 1e-4f &&
               std::abs(saturation - o.saturation) < 1e-4f &&
               std::abs(exposure - o.exposure) < 1e-4f &&
               std::abs(temperature - o.temperature) < 0.5f &&
               std::abs(tint - o.tint) < 0.1f;
    }
    bool operator!=(const GpuPixelParams& o) const { return !(*this == o); }
};

class GpuPixelEngine {
public:
    GpuPixelEngine();
    ~GpuPixelEngine();

    bool ensureInitialized();
    bool processRgbaFrame(const uint8_t* inputRgba, int width, int height,
                          const GpuPixelParams& params, std::vector<uint8_t>& outRgba);
    bool processRgbaToI420Frame(const uint8_t* inputRgba, int width, int height,
                                const GpuPixelParams& params, std::vector<uint8_t>& outI420);

private:
    void rebuildChainIfNeeded(uint32_t mask, bool useYuvSink);
    void applyUniforms(const GpuPixelParams& params, uint32_t mask);

    std::mutex mutex_;
    bool initialized_ = false;
    uint32_t currentMask_ = 0xFFFFFFFFu;
    bool currentUseYuv_ = false;

    std::shared_ptr<gpupixel::SourceRawData> source_;
    std::shared_ptr<gpupixel::BeautyFaceFilter> beauty_;
    std::shared_ptr<gpupixel::BrightnessFilter> brightness_;
    std::shared_ptr<gpupixel::ContrastFilter> contrast_;
    std::shared_ptr<gpupixel::SaturationFilter> saturation_;
    std::shared_ptr<gpupixel::ExposureFilter> exposure_;
    std::shared_ptr<gpupixel::WhiteBalanceFilter> whiteBalance_;
    std::shared_ptr<gpupixel::SinkRawData> sinkRgba_;
    std::shared_ptr<gpupixel::SinkRawYuv> sinkYuv_;
};
