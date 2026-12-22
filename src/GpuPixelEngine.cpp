#include "GpuPixelEngine.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <cmath>
#include <cstring>

#include "gpupixel/gpupixel.h"

using namespace gpupixel;

GpuPixelEngine::GpuPixelEngine() = default;

GpuPixelEngine::~GpuPixelEngine() {
    std::lock_guard<std::mutex> lock(mutex_);
    sink_.reset();
    whiteBalance_.reset();
    exposure_.reset();
    saturation_.reset();
    contrast_.reset();
    brightness_.reset();
    beauty_.reset();
    source_.reset();
}

bool GpuPixelEngine::ensureInitialized() {
    if (initialized_) return true;

    // Set GPUPixel resource root so BeautyFaceUnitFilter finds res/lookup_*.png
    const QString appDir = QCoreApplication::applicationDirPath();
    const QString envRes = qEnvironmentVariable("GPUPIXEL_RESOURCE_PATH");
    if (QFileInfo::exists(QDir(appDir).filePath("res/lookup_gray.png"))) {
        GPUPixel::SetResourcePath(appDir.toStdString());
    } else if (!envRes.isEmpty() && QFileInfo::exists(QDir(envRes).filePath("res/lookup_gray.png"))) {
        GPUPixel::SetResourcePath(envRes.toStdString());
    } else {
        // Fallback: check relative parent directories for dev builds
        QDir relDir(appDir);
        if (relDir.cd("../../gpupixel/build-win/out") && QFileInfo::exists(relDir.filePath("res/lookup_gray.png"))) {
            GPUPixel::SetResourcePath(relDir.absolutePath().toStdString());
        }
    }

    source_ = SourceRawData::Create();
    beauty_ = BeautyFaceFilter::Create();
    brightness_ = BrightnessFilter::Create(0.0f);
    contrast_ = ContrastFilter::Create();
    saturation_ = SaturationFilter::Create();
    exposure_ = ExposureFilter::Create();
    whiteBalance_ = WhiteBalanceFilter::Create();
    sink_ = SinkRawData::Create();

    if (!source_ || !beauty_ || !brightness_ || !contrast_ ||
        !saturation_ || !exposure_ || !whiteBalance_ || !sink_) {
        return false;
    }

    source_->AddSink(beauty_)
        ->AddSink(brightness_)
        ->AddSink(contrast_)
        ->AddSink(saturation_)
        ->AddSink(exposure_)
        ->AddSink(whiteBalance_)
        ->AddSink(sink_);

    initialized_ = true;
    return true;
}

bool GpuPixelEngine::processRgbaFrame(const uint8_t* inputRgba, int width, int height,
                                      const GpuPixelParams& params, std::vector<uint8_t>& outRgba) {
    if (!inputRgba || width <= 0 || height <= 0) return false;

    std::lock_guard<std::mutex> lock(mutex_);
    if (!ensureInitialized()) return false;

    // Calibrated edge-preserving smoothing curve:
    // GPUPixel default delta=7.07 is too strict (barely visible); delta<2.0 blurs edges too aggressively.
    // Mapping delta 6.5 -> 3.5 with blurAlpha 0 -> 0.9 gives clear, natural skin smoothing while keeping eyes/edges crisp.
    beauty_->SetHighPassDelta(6.5f - params.smoothing * 3.0f);
    beauty_->SetBlurAlpha(params.smoothing * 0.90f);
    beauty_->SetWhite(params.whitening * 0.45f);
    beauty_->SetSharpen(params.sharpen * 0.85f);
    brightness_->setBrightness(params.brightness);
    contrast_->setContrast(params.contrast);
    saturation_->setSaturation(params.saturation);
    exposure_->SetExposure(params.exposure);
    whiteBalance_->setTemperature(params.temperature);
    whiteBalance_->setTint(params.tint);

    source_->ProcessData(inputRgba, width, height, width * 4, GPUPIXEL_FRAME_TYPE_RGBA);

    const uint8_t* result = sink_->GetRgbaBuffer();
    if (!result) return false;

    const size_t bytes = static_cast<size_t>(width) * static_cast<size_t>(height) * 4;
    outRgba.resize(bytes);
    std::memcpy(outRgba.data(), result, bytes);
    return true;
}
