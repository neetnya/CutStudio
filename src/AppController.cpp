#include "AppController.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QMetaObject>
#include <QUrl>
#include <algorithm>

AppController::AppController(QObject* parent) : QObject(parent) {
    // Probe hardware encoders asynchronously at startup
    std::thread([this]() {
        auto probe = engine_.probeEncoders();
        QMetaObject::invokeMethod(this, [this, probe]() {
            encoderProbe_ = probe;
            if (probe.nvencAvailable) {
                encoderStatusText_ = "NVENC 就绪";
                appendLog("[编码器] " + probe.nvencMessage);
            } else if (probe.mfAvailable) {
                encoderStatusText_ = "MediaFoundation 硬件加速";
                appendLog("[编码器] NVENC 不可用: " + probe.nvencMessage);
                appendLog("[编码器] 已自动启用 Windows MediaFoundation (h264_mf) GPU 硬件加速！");
            } else {
                encoderStatusText_ = "CPU (libx264)";
                appendLog("[编码器] 未检测到可用硬件编码器，使用 CPU libx264。原因: " + probe.nvencMessage);
            }
            emit encoderProbed();
        }, Qt::QueuedConnection);
    }).detach();
}

AppController::~AppController() {
    cancelFlag_.store(true);
    kfCancel_.store(true);
    if (workerThread_.joinable()) workerThread_.join();
    if (kfThread_.joinable()) kfThread_.join();
}

void AppController::attachVideoItem(MpvVideoItem* item) {
    videoItem_ = item;
    if (videoItem_) {
        connect(videoItem_, &MpvVideoItem::logMessage, this, &AppController::appendLog);
        pushGpuParamsToPlayer();
        if (videoItem_->mpvAvailable()) {
            appendLog("[预览] libmpv OpenGL 硬件解码内核就绪（支持 MKV / HEVC / 10bit / 外挂字幕 / GPUPixel 实时预览）。");
        } else {
            appendLog("[警告] 未找到 libmpv-2.dll，预览画面不可用。请将 libmpv-2.dll 放到程序目录。");
        }
    }
}

QString AppController::currentFileName() const {
    return currentVideoPath_.isEmpty() ? QString() : QFileInfo(currentVideoPath_).fileName();
}

QVariantList AppController::keyframes() const {
    QVariantList out;
    out.reserve(keyframes_.size());
    for (double k : keyframes_) out.push_back(k);
    return out;
}

QVariantList AppController::subtitleStreams() const {
    QVariantList out;
    for (const auto& s : currentProbe_.subtitleStreams) {
        QVariantMap m;
        m["relativeIndex"] = s.relativeIndex;
        m["globalIndex"] = s.globalIndex;
        m["codecName"] = s.codecName;
        m["language"] = s.language;
        m["label"] = s.displayLabel();
        m["ext"] = FFmpegEngine::subExtForCodec(s.codecName);
        out.push_back(m);
    }
    return out;
}

void AppController::setSelectedEncoder(const QString& e) {
    if (selectedEncoder_ != e) {
        selectedEncoder_ = e;
        emit settingsChanged();
    }
}

void AppController::setQuality(int q) {
    q = std::clamp(q, 10, 35);
    if (quality_ != q) {
        quality_ = q;
        emit settingsChanged();
    }
}

void AppController::setFfmpegPath(const QString& p) {
    engine_.ffmpegPath = p.trimmed().isEmpty() ? "ffmpeg" : p.trimmed();
    emit settingsChanged();
}

void AppController::setFfprobePath(const QString& p) {
    engine_.ffprobePath = p.trimmed().isEmpty() ? "ffprobe" : p.trimmed();
    emit settingsChanged();
}

// GPUPixel setters
void AppController::setGpuEnabled(bool v) { gpuParams_.enabled = v; pushGpuParamsToPlayer(); emit gpuParamsChanged(); }
void AppController::setGpuSmoothing(double v) { gpuParams_.smoothing = static_cast<float>(v); pushGpuParamsToPlayer(); emit gpuParamsChanged(); }
void AppController::setGpuWhitening(double v) { gpuParams_.whitening = static_cast<float>(v); pushGpuParamsToPlayer(); emit gpuParamsChanged(); }
void AppController::setGpuSharpen(double v) { gpuParams_.sharpen = static_cast<float>(v); pushGpuParamsToPlayer(); emit gpuParamsChanged(); }
void AppController::setGpuBrightness(double v) { gpuParams_.brightness = static_cast<float>(v); pushGpuParamsToPlayer(); emit gpuParamsChanged(); }
void AppController::setGpuContrast(double v) { gpuParams_.contrast = static_cast<float>(v); pushGpuParamsToPlayer(); emit gpuParamsChanged(); }
void AppController::setGpuSaturation(double v) { gpuParams_.saturation = static_cast<float>(v); pushGpuParamsToPlayer(); emit gpuParamsChanged(); }
void AppController::setGpuExposure(double v) { gpuParams_.exposure = static_cast<float>(v); pushGpuParamsToPlayer(); emit gpuParamsChanged(); }
void AppController::setGpuTemperature(double v) { gpuParams_.temperature = static_cast<float>(v); pushGpuParamsToPlayer(); emit gpuParamsChanged(); }
void AppController::setGpuTint(double v) { gpuParams_.tint = static_cast<float>(v); pushGpuParamsToPlayer(); emit gpuParamsChanged(); }

void AppController::resetGpuParams() {
    bool wasEnabled = gpuParams_.enabled;
    gpuParams_ = GpuPixelParams{};
    gpuParams_.enabled = wasEnabled;
    pushGpuParamsToPlayer();
    emit gpuParamsChanged();
}

void AppController::pushGpuParamsToPlayer() {
    if (videoItem_) videoItem_->setGpuPixelParams(gpuParams_);
}

QString AppController::urlToLocalPath(const QUrl& url) const {
    return url.isLocalFile() ? url.toLocalFile() : url.toString();
}

QString AppController::defaultOutputPath(const QString& suffix, const QString& ext) const {
    if (currentVideoPath_.isEmpty()) return QString("output%1%2").arg(suffix, ext);
    QFileInfo fi(currentVideoPath_);
    return fi.dir().filePath(fi.completeBaseName() + suffix + ext);
}

QUrl AppController::defaultOutputUrl(const QString& suffix, const QString& ext) const {
    return QUrl::fromLocalFile(defaultOutputPath(suffix, ext));
}

QUrl AppController::defaultOutputDirUrl() const {
    if (currentVideoPath_.isEmpty()) return QUrl::fromLocalFile(QDir::homePath());
    return QUrl::fromLocalFile(QFileInfo(currentVideoPath_).absolutePath());
}

QUrl AppController::defaultMergeOutputUrl() const {
    if (mergeFiles_.isEmpty()) return QUrl::fromLocalFile(QDir::home().filePath("merged_output.mp4"));
    QFileInfo fi(mergeFiles_.first());
    return QUrl::fromLocalFile(fi.dir().filePath(fi.completeBaseName() + "_merged.mp4"));
}

QString AppController::fileBaseName(const QString& path) const {
    return QFileInfo(path).fileName();
}

void AppController::clearLog() {
    logText_.clear();
    emit logChanged();
}

void AppController::cancelTask() {
    cancelFlag_.store(true);
}

void AppController::appendLog(const QString& line) {
    QMetaObject::invokeMethod(this, [this, line]() {
        if (logText_.size() > 120000) {
            logText_ = logText_.right(60000);
        }
        logText_ += line + "\n";
        emit logChanged();
    }, Qt::QueuedConnection);
}

void AppController::setStatus(const QString& text, const QString& color) {
    QMetaObject::invokeMethod(this, [this, text, color]() {
        statusText_ = text;
        statusColor_ = color;
        emit statusChanged();
    }, Qt::QueuedConnection);
}

void AppController::openVideo(const QString& localPath) {
    if (localPath.isEmpty() || !QFileInfo::exists(localPath)) return;
    currentVideoPath_ = localPath;
    emit currentVideoChanged();

    if (videoItem_) videoItem_->loadFile(localPath);
    segments_.clear();
    keyframes_.clear();
    emit keyframesReady();
    appendLog("[加载] " + localPath);

    QString err;
    currentProbe_ = engine_.probeMedia(localPath, &err);
    if (!err.isEmpty()) {
        appendLog("[错误] ffprobe 失败: " + err);
    }

    if (currentProbe_.durationSeconds > 0) {
        segments_.addSegment("分段 1", 0.0, currentProbe_.durationSeconds);
    }
    mediaSummary_ = QString("%1 %2x%3 %4fps | 音频: %5 | 字幕: %6")
                        .arg(currentProbe_.videoCodec)
                        .arg(currentProbe_.width).arg(currentProbe_.height)
                        .arg(currentProbe_.fps, 0, 'f', 2)
                        .arg(currentProbe_.hasAudio ? currentProbe_.audioCodec : "无")
                        .arg(currentProbe_.subtitleStreams.size());
    appendLog("[媒体信息] " + mediaSummary_);
    emit currentVideoChanged();
    emit mediaProbed();

    // Probe keyframes asynchronously
    kfCancel_.store(true);
    if (kfThread_.joinable()) kfThread_.join();
    kfCancel_.store(false);
    QString targetPath = localPath;
    kfThread_ = std::thread([this, targetPath]() {
        auto kfs = engine_.probeKeyframes(targetPath, kfCancel_);
        if (kfCancel_.load()) return;
        QMetaObject::invokeMethod(this, [this, targetPath, kfs]() {
            if (currentVideoPath_ == targetPath) {
                keyframes_ = kfs;
                emit keyframesReady();
                appendLog(QString("[关键帧] 已在时间轴标注 %1 个关键帧。").arg(kfs.size()));
            }
        }, Qt::QueuedConnection);
    });
}

void AppController::handleDroppedUrls(const QList<QUrl>& urls) {
    if (urls.isEmpty()) return;
    QString first = urlToLocalPath(urls[0]);
    QString ext = QFileInfo(first).suffix().toLower();
    if (ext == "srt" || ext == "ass" || ext == "ssa" || ext == "vtt") {
        previewSubtitle(first);
        emit subtitleDropped(first);
    } else if (urls.size() == 1) {
        openVideo(first);
    } else {
        // Multiple files dropped: open first video & also add all to merge/batch if desired
        openVideo(first);
        addBatchFiles(urls);
        appendLog(QString("[拖入] 已加载首个视频，并将 %1 个文件加入批量队列。").arg(urls.size()));
    }
}

void AppController::jumpKeyframe(int direction) {
    if (keyframes_.isEmpty() || !videoItem_) return;
    double cur = videoItem_->currentTime();
    if (direction < 0) {
        double target = 0.0;
        for (double k : keyframes_) {
            if (k < cur - 0.08) target = k;
            else break;
        }
        videoItem_->seekAbsolute(target);
    } else {
        for (double k : keyframes_) {
            if (k > cur + 0.08) {
                videoItem_->seekAbsolute(k);
                return;
            }
        }
    }
}

void AppController::setCurrentSegmentIn() {
    if (!videoItem_ || segments_.selectedIndex() < 0) return;
    segments_.setSegmentStart(segments_.selectedIndex(), videoItem_->currentTime());
}

void AppController::setCurrentSegmentOut() {
    if (!videoItem_ || segments_.selectedIndex() < 0) return;
    double dur = currentProbe_.durationSeconds > 0 ? currentProbe_.durationSeconds : videoItem_->duration();
    segments_.setSegmentEnd(segments_.selectedIndex(), videoItem_->currentTime(), dur);
}

void AppController::addSegmentAtPlayhead() {
    if (!videoItem_) return;
    double dur = currentProbe_.durationSeconds > 0 ? currentProbe_.durationSeconds : videoItem_->duration();
    if (dur <= 0) return;
    double cur = videoItem_->currentTime();
    double end = std::min(dur, cur + 15.0);
    if (end - cur < 0.5) cur = std::max(0.0, dur - 5.0);
    segments_.addSegment(QString("分段 %1").arg(segments_.rowCount() + 1), cur, std::min(dur, std::max(end, cur + 1.0)));
}

void AppController::deleteSelectedSegment() {
    if (segments_.selectedIndex() >= 0) {
        segments_.removeSegment(segments_.selectedIndex());
    }
}

void AppController::runBackgroundTask(const QString& statusMsg, std::function<bool(QString*)> work) {
    if (busy_.exchange(true)) {
        appendLog("[提示] 当前已有任务正在运行，请等待完成或先点击停止。");
        return;
    }
    emit busyChanged();
    cancelFlag_.store(false);
    setStatus(statusMsg, "#F59E0B");

    if (workerThread_.joinable()) workerThread_.join();
    workerThread_ = std::thread([this, work = std::move(work)]() {
        QString err;
        bool ok = work(&err);
        QMetaObject::invokeMethod(this, [this, ok, err]() {
            busy_.store(false);
            emit busyChanged();
            if (cancelFlag_.load()) {
                setStatus("已中止", "#94A3B8");
                appendLog("[中止] 任务已取消。");
                emit taskCompleted(false, "任务已中止");
            } else if (ok) {
                setStatus("完成", "#10B981");
                emit taskCompleted(true, "执行完成");
            } else {
                setStatus("出错", "#EF4444");
                appendLog("[错误] " + err);
                emit taskCompleted(false, err);
            }
        }, Qt::QueuedConnection);
    });
}

void AppController::exportSegments(const QString& outputPathOrDir,
                                   bool mergeIntoSingleFile,
                                   bool losslessMode,
                                   const QString& encoder,
                                   int quality,
                                   const QString& bitrateKbps,
                                   bool applyGpuPixel,
                                   const QString& burnSubPath) {
    auto segs = segments_.enabledSegments();
    QString input = currentVideoPath_;
    GpuPixelParams gp = gpuParams_;
    gp.enabled = applyGpuPixel;
    auto gpEngine = videoItem_ ? videoItem_->gpuPixelEngine() : std::make_shared<GpuPixelEngine>();

    runBackgroundTask("正在导出裁剪视频...", [=](QString* err) {
        return engine_.exportSegments(input, segs, outputPathOrDir, mergeIntoSingleFile,
                                      losslessMode, encoder, quality, bitrateKbps,
                                      gp, gpEngine, burnSubPath,
                                      [this](const QString& l) { appendLog(l); }, cancelFlag_, err);
    });
}

void AppController::addMergeFiles(const QList<QUrl>& urls) {
    for (const auto& u : urls) {
        QString p = urlToLocalPath(u);
        if (!p.isEmpty() && QFileInfo::exists(p)) mergeFiles_ << p;
    }
    emit mergeFilesChanged();
}

void AppController::moveMergeFile(int from, int to) {
    if (from < 0 || from >= mergeFiles_.size() || to < 0 || to >= mergeFiles_.size()) return;
    mergeFiles_.move(from, to);
    emit mergeFilesChanged();
}

void AppController::removeMergeFile(int index) {
    if (index < 0 || index >= mergeFiles_.size()) return;
    mergeFiles_.removeAt(index);
    emit mergeFilesChanged();
}

void AppController::clearMergeFiles() {
    mergeFiles_.clear();
    emit mergeFilesChanged();
}

void AppController::startMerge(const QString& outputPath, int strategyIndex) {
    QStringList files = mergeFiles_;
    MergeStrategy strat = static_cast<MergeStrategy>(std::clamp(strategyIndex, 0, 3));
    QString enc = selectedEncoder_;
    int q = quality_;
    runBackgroundTask("正在合并视频...", [=](QString* err) {
        return engine_.mergeVideos(files, outputPath, strat, enc, q,
                                   [this](const QString& l) { appendLog(l); }, cancelFlag_, err);
    });
}

void AppController::startDemux(const QString& outputDir, bool extractVideo, bool extractAudio) {
    QString input = currentVideoPath_;
    runBackgroundTask("正在无损分离音视频...", [=](QString* err) {
        return engine_.demuxAv(input, outputDir, extractVideo, extractAudio,
                               [this](const QString& l) { appendLog(l); }, cancelFlag_, err);
    });
}

void AppController::startMuxAv(const QString& videoPath, const QString& audioPath,
                               const QString& outputPath, bool shortest, bool toAac) {
    runBackgroundTask("正在合并音视频...", [=](QString* err) {
        return engine_.muxAv(videoPath, audioPath, outputPath, shortest, toAac,
                             [this](const QString& l) { appendLog(l); }, cancelFlag_, err);
    });
}

void AppController::previewSubtitle(const QString& subPath) {
    if (videoItem_ && QFileInfo::exists(subPath)) {
        videoItem_->addSubtitle(subPath);
        appendLog("[字幕预览] 已加载到画面: " + QFileInfo(subPath).fileName());
    }
}

void AppController::startExtractSubtitle(int subRelIndex, const QString& outputPath) {
    QString input = currentVideoPath_;
    runBackgroundTask("正在提取内封字幕...", [=](QString* err) {
        return engine_.extractSubtitle(input, subRelIndex, outputPath,
                                       [this](const QString& l) { appendLog(l); }, cancelFlag_, err);
    });
}

void AppController::startSoftMuxSubtitle(const QString& subPath, const QString& outputPath, const QString& lang) {
    QString input = currentVideoPath_;
    runBackgroundTask("正在软封装字幕...", [=](QString* err) {
        return engine_.softMuxSubtitle(input, subPath, outputPath, lang,
                                       [this](const QString& l) { appendLog(l); }, cancelFlag_, err);
    });
}

void AppController::startBurnSubtitle(const QString& subPath, const QString& outputPath, bool copyAudio) {
    QString input = currentVideoPath_;
    QString enc = selectedEncoder_;
    int q = quality_;
    runBackgroundTask("正在硬写入字幕...", [=](QString* err) {
        return engine_.burnSubtitle(input, subPath, outputPath, enc, q, copyAudio,
                                    [this](const QString& l) { appendLog(l); }, cancelFlag_, err);
    });
}

// Batch Tools
void AppController::addBatchFiles(const QList<QUrl>& urls) {
    for (const auto& u : urls) {
        QString p = urlToLocalPath(u);
        if (!p.isEmpty() && QFileInfo::exists(p) && !batchFiles_.contains(p)) batchFiles_ << p;
    }
    emit batchFilesChanged();
}

void AppController::addBatchFolder(const QUrl& folderUrl, const QStringList& extensions) {
    QString dirPath = urlToLocalPath(folderUrl);
    if (dirPath.isEmpty()) return;
    QDir dir(dirPath);
    QStringList filters;
    for (const auto& e : extensions) filters << ("*." + e);
    for (const QFileInfo& fi : dir.entryInfoList(filters, QDir::Files, QDir::Name)) {
        QString p = fi.absoluteFilePath();
        if (!batchFiles_.contains(p)) batchFiles_ << p;
    }
    emit batchFilesChanged();
}

void AppController::removeBatchFile(int index) {
    if (index < 0 || index >= batchFiles_.size()) return;
    batchFiles_.removeAt(index);
    emit batchFilesChanged();
}

void AppController::clearBatchFiles() {
    batchFiles_.clear();
    emit batchFilesChanged();
}

void AppController::startBatchCompress(const QString& outputDir, const QString& bitrateKbps,
                                       bool keepResolution, int targetW, int targetH, bool useNvdec) {
    QStringList files = batchFiles_;
    QString enc = selectedEncoder_;
    int q = quality_;
    runBackgroundTask("正在批量压缩视频...", [=](QString* err) {
        return engine_.batchCompress(files, outputDir, enc, bitrateKbps, q,
                                     keepResolution, targetW, targetH, useNvdec,
                                     [this](const QString& l) { appendLog(l); }, cancelFlag_, err);
    });
}

void AppController::startBatchConvertAudio(const QString& outputDir, const QString& targetFmt, const QString& bitrateKbps) {
    QStringList files = batchFiles_;
    runBackgroundTask("正在批量转换音频...", [=](QString* err) {
        return engine_.batchConvertAudio(files, outputDir, targetFmt, bitrateKbps,
                                         [this](const QString& l) { appendLog(l); }, cancelFlag_, err);
    });
}

void AppController::startBatchStripAudio(const QString& outputDir) {
    QStringList files = batchFiles_;
    runBackgroundTask("正在批量去除音频...", [=](QString* err) {
        return engine_.batchStripAudio(files, outputDir,
                                       [this](const QString& l) { appendLog(l); }, cancelFlag_, err);
    });
}

void AppController::startBatchExtractSubtitles(const QString& outputDir, const QString& targetExt) {
    QStringList files = batchFiles_;
    runBackgroundTask("正在批量提取字幕...", [=](QString* err) {
        return engine_.batchExtractSubtitles(files, outputDir, targetExt,
                                             [this](const QString& l) { appendLog(l); }, cancelFlag_, err);
    });
}

void AppController::startBatchAutoSoftMux(const QString& outputDir, const QString& lang) {
    QStringList files = batchFiles_;
    runBackgroundTask("正在批量同名封装字幕...", [=](QString* err) {
        return engine_.batchAutoSoftMuxSubtitles(files, outputDir, lang,
                                                 [this](const QString& l) { appendLog(l); }, cancelFlag_, err);
    });
}

void AppController::startBatchCleanVtt(const QString& rootDir) {
    runBackgroundTask("正在批量清理 .wav.vtt 文件名...", [=](QString*) {
        engine_.batchCleanWavVttNames(rootDir, [this](const QString& l) { appendLog(l); });
        return true;
    });
}
