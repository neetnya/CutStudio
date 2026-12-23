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
    sinkYuv_.reset();
    sinkRgba_.reset();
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

    const QString appDir = QCoreApplication::applicationDirPath();
    const QString envRes = qEnvironmentVariable("GPUPIXEL_RESOURCE_PATH");
    if (QFileInfo::exists(QDir(appDir).filePath("res/lookup_gray.png"))) {
        GPUPixel::SetResourcePath(appDir.toStdString());
    } else if (!envRes.isEmpty() && QFileInfo::exists(QDir(envRes).filePath("res/lookup_gray.png"))) {
        GPUPixel::SetResourcePath(envRes.toStdString());
    } else {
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
    sinkRgba_ = SinkRawData::Create();
    sinkYuv_ = SinkRawYuv::Create();

    if (!source_ || !beauty_ || !brightness_ || !contrast_ ||
        !saturation_ || !exposure_ || !whiteBalance_ || !sinkRgba_ || !sinkYuv_) {
        return false;
    }

    initialized_ = true;
    return true;
}

void GpuPixelEngine::rebuildChainIfNeeded(uint32_t mask, bool useYuvSink) {
    if (mask == currentMask_ && useYuvSink == currentUseYuv_) return;

    // Detach previous links so inactive filters incur ZERO GPU passes!
    source_->RemoveAllSinks();
    beauty_->RemoveAllSinks();
    brightness_->RemoveAllSinks();
    contrast_->RemoveAllSinks();
    saturation_->RemoveAllSinks();
    exposure_->RemoveAllSinks();
    whiteBalance_->RemoveAllSinks();

    std::shared_ptr<Source> tail = source_;
    if (mask & (1u << 0)) tail = tail->AddSink(beauty_);
    if (mask & (1u << 1)) tail = tail->AddSink(brightness_);
    if (mask & (1u << 2)) tail = tail->AddSink(contrast_);
    if (mask & (1u << 3)) tail = tail->AddSink(saturation_);
    if (mask & (1u << 4)) tail = tail->AddSink(exposure_);
    if (mask & (1u << 5)) tail = tail->AddSink(whiteBalance_);

    if (useYuvSink) tail->AddSink(sinkYuv_);
    else tail->AddSink(sinkRgba_);

    currentMask_ = mask;
    currentUseYuv_ = useYuvSink;
}

void GpuPixelEngine::applyUniforms(const GpuPixelParams& params, uint32_t mask) {
    if (mask & (1u << 0)) {
        beauty_->SetHighPassDelta(6.5f - params.smoothing * 3.0f);
        beauty_->SetBlurAlpha(params.smoothing * 0.90f);
        beauty_->SetWhite(params.whitening);
        beauty_->SetSharpen(params.sharpen * 0.85f);
    }
    if (mask & (1u << 1)) brightness_->setBrightness(params.brightness);
    if (mask & (1u << 2)) contrast_->setContrast(params.contrast);
    if (mask & (1u << 3)) saturation_->setSaturation(params.saturation);
    if (mask & (1u << 4)) exposure_->SetExposure(params.exposure);
    if (mask & (1u << 5)) {
        whiteBalance_->setTemperature(params.temperature);
        whiteBalance_->setTint(params.tint);
    }
}

bool GpuPixelEngine::processRgbaFrame(const uint8_t* inputRgba, int width, int height,
                                      const GpuPixelParams& params, std::vector<uint8_t>& outRgba) {
    if (!inputRgba || width <= 0 || height <= 0) return false;

    std::lock_guard<std::mutex> lock(mutex_);
    if (!ensureInitialized()) return false;

    const uint32_t mask = params.activeFilterMask();
    rebuildChainIfNeeded(mask, /*useYuvSink=*/false);
    applyUniforms(params, mask);

    source_->ProcessData(inputRgba, width, height, width * 4, GPUPIXEL_FRAME_TYPE_RGBA);

    const uint8_t* result = sinkRgba_->GetRgbaBuffer();
    if (!result) return false;

    const size_t bytes = static_cast<size_t>(width) * static_cast<size_t>(height) * 4;
    outRgba.resize(bytes);
    std::memcpy(outRgba.data(), result, bytes);
    return true;
}

bool GpuPixelEngine::processRgbaToI420Frame(const uint8_t* inputRgba, int width, int height,
                                            const GpuPixelParams& params, std::vector<uint8_t>& outI420) {
    if (!inputRgba || width <= 0 || height <= 0) return false;

    std::lock_guard<std::mutex> lock(mutex_);
    if (!ensureInitialized()) return false;

    const uint32_t mask = params.activeFilterMask();
    rebuildChainIfNeeded(mask, /*useYuvSink=*/true);
    applyUniforms(params, mask);

    source_->ProcessData(inputRgba, width, height, width * 4, GPUPIXEL_FRAME_TYPE_RGBA);

    // SinkRawYuv packs YUV420p on the GPU and reads back only 3.1MB (2.67x less PCIe traffic, zero CPU convert!)
    const size_t i420Bytes = static_cast<size_t>(width) * static_cast<size_t>(height) * 3 / 2;
    outI420.resize(i420Bytes);
    sinkYuv_->GetI420Buffer(outI420.data());
    return true;
}
