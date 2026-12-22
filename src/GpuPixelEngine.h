#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

namespace gpupixel {
class SourceRawData;
class SinkRawData;
class BeautyFaceFilter;
class BrightnessFilter;
class ContrastFilter;
class SaturationFilter;
class ExposureFilter;
class WhiteBalanceFilter;
}

struct GpuPixelParams {
    bool enabled = false;
    float smoothing = 0.0f;    // 0.0 .. 1.0 (BeautyFaceFilter::SetBlurAlpha)
    float whitening = 0.0f;    // 0.0 .. 0.5 (BeautyFaceFilter::SetWhite)
    float sharpen = 0.0f;      // 0.0 .. 1.0 (BeautyFaceFilter::SetSharpen)
    float brightness = 0.0f;   // -0.5 .. 0.5
    float contrast = 1.0f;     // 0.5 .. 2.0
    float saturation = 1.0f;   // 0.0 .. 2.0
    float exposure = 0.0f;     // -2.0 .. 2.0
    float temperature = 5000.0f; // 2500 .. 8500
    float tint = 0.0f;         // -100 .. 100

    bool hasActiveEffect() const {
        if (!enabled) return false;
        return smoothing > 0.001f || whitening > 0.001f || sharpen > 0.001f ||
               std::abs(brightness) > 0.001f || std::abs(contrast - 1.0f) > 0.001f ||
               std::abs(saturation - 1.0f) > 0.001f || std::abs(exposure) > 0.001f ||
               std::abs(temperature - 5000.0f) > 5.0f || std::abs(tint) > 0.5f;
    }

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

/// Thread-safe wrapper around GPUPixel's self-contained OpenGL pipeline.
/// GPUPixel internally creates its own hidden GLFW OpenGL context on its DispatchQueue,
/// so it never collides with Qt Quick's or libmpv's OpenGL context.
class GpuPixelEngine {
public:
    GpuPixelEngine();
    ~GpuPixelEngine();

    bool ensureInitialized();
    bool processRgbaFrame(const uint8_t* inputRgba, int width, int height,
                          const GpuPixelParams& params, std::vector<uint8_t>& outRgba);

private:
    std::mutex mutex_;
    bool initialized_ = false;

    std::shared_ptr<gpupixel::SourceRawData> source_;
    std::shared_ptr<gpupixel::BeautyFaceFilter> beauty_;
    std::shared_ptr<gpupixel::BrightnessFilter> brightness_;
    std::shared_ptr<gpupixel::ContrastFilter> contrast_;
    std::shared_ptr<gpupixel::SaturationFilter> saturation_;
    std::shared_ptr<gpupixel::ExposureFilter> exposure_;
    std::shared_ptr<gpupixel::WhiteBalanceFilter> whiteBalance_;
    std::shared_ptr<gpupixel::SinkRawData> sink_;
};
