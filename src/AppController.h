#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <atomic>
#include <mutex>
#include <thread>

#include "FFmpegEngine.h"
#include "GpuPixelEngine.h"
#include "MpvVideoItem.h"
#include "SegmentModel.h"

class AppController : public QObject {
    Q_OBJECT

    Q_PROPERTY(SegmentModel* segments READ segments CONSTANT)
    Q_PROPERTY(QString currentVideoPath READ currentVideoPath NOTIFY currentVideoChanged)
    Q_PROPERTY(QString currentFileName READ currentFileName NOTIFY currentVideoChanged)
    Q_PROPERTY(QString mediaSummary READ mediaSummary NOTIFY currentVideoChanged)
    Q_PROPERTY(double duration READ duration NOTIFY mediaProbed)
    Q_PROPERTY(QVariantList keyframes READ keyframes NOTIFY keyframesReady)
    Q_PROPERTY(QVariantList subtitleStreams READ subtitleStreams NOTIFY mediaProbed)

    Q_PROPERTY(QStringList mergeFiles READ mergeFiles NOTIFY mergeFilesChanged)
    Q_PROPERTY(QStringList batchFiles READ batchFiles NOTIFY batchFilesChanged)

    Q_PROPERTY(bool nvencAvailable READ nvencAvailable NOTIFY encoderProbed)
    Q_PROPERTY(bool mfAvailable READ mfAvailable NOTIFY encoderProbed)
    Q_PROPERTY(QString encoderStatusText READ encoderStatusText NOTIFY encoderProbed)
    Q_PROPERTY(QString selectedEncoder READ selectedEncoder WRITE setSelectedEncoder NOTIFY settingsChanged)
    Q_PROPERTY(int quality READ quality WRITE setQuality NOTIFY settingsChanged)
    Q_PROPERTY(QString ffmpegPath READ ffmpegPath WRITE setFfmpegPath NOTIFY settingsChanged)
    Q_PROPERTY(QString ffprobePath READ ffprobePath WRITE setFfprobePath NOTIFY settingsChanged)

    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusChanged)
    Q_PROPERTY(QString statusColor READ statusColor NOTIFY statusChanged)
    Q_PROPERTY(QString logText READ logText NOTIFY logChanged)

    Q_PROPERTY(bool gpuEnabled READ gpuEnabled WRITE setGpuEnabled NOTIFY gpuParamsChanged)
    Q_PROPERTY(double gpuSmoothing READ gpuSmoothing WRITE setGpuSmoothing NOTIFY gpuParamsChanged)
    Q_PROPERTY(double gpuWhitening READ gpuWhitening WRITE setGpuWhitening NOTIFY gpuParamsChanged)
    Q_PROPERTY(double gpuSharpen READ gpuSharpen WRITE setGpuSharpen NOTIFY gpuParamsChanged)
    Q_PROPERTY(double gpuBrightness READ gpuBrightness WRITE setGpuBrightness NOTIFY gpuParamsChanged)
    Q_PROPERTY(double gpuContrast READ gpuContrast WRITE setGpuContrast NOTIFY gpuParamsChanged)
    Q_PROPERTY(double gpuSaturation READ gpuSaturation WRITE setGpuSaturation NOTIFY gpuParamsChanged)
    Q_PROPERTY(double gpuExposure READ gpuExposure WRITE setGpuExposure NOTIFY gpuParamsChanged)
    Q_PROPERTY(double gpuTemperature READ gpuTemperature WRITE setGpuTemperature NOTIFY gpuParamsChanged)
    Q_PROPERTY(double gpuTint READ gpuTint WRITE setGpuTint NOTIFY gpuParamsChanged)

public:
    explicit AppController(QObject* parent = nullptr);
    ~AppController() override;

    Q_INVOKABLE void attachVideoItem(MpvVideoItem* item);

    SegmentModel* segments() { return &segments_; }
    QString currentVideoPath() const { return currentVideoPath_; }
    QString currentFileName() const;
    QString mediaSummary() const { return mediaSummary_; }
    double duration() const { return currentProbe_.durationSeconds; }
    QVariantList keyframes() const;
    QVariantList subtitleStreams() const;

    QStringList mergeFiles() const { return mergeFiles_; }
    QStringList batchFiles() const { return batchFiles_; }

    bool nvencAvailable() const { return encoderProbe_.nvencAvailable; }
    bool mfAvailable() const { return encoderProbe_.mfAvailable; }
    QString encoderStatusText() const { return encoderStatusText_; }
    QString selectedEncoder() const { return selectedEncoder_; }
    void setSelectedEncoder(const QString& e);
    int quality() const { return quality_; }
    void setQuality(int q);
    QString ffmpegPath() const { return engine_.ffmpegPath(); }
    void setFfmpegPath(const QString& p);
    QString ffprobePath() const { return engine_.ffprobePath(); }
    void setFfprobePath(const QString& p);

    bool busy() const { return busy_.load(); }
    double progress() const { return progress_.load(); }
    QString statusText() const { return statusText_; }
    QString statusColor() const { return statusColor_; }
    QString logText() const { return logText_; }

    bool gpuEnabled() const { return gpuParams_.enabled; }
    void setGpuEnabled(bool v);
    double gpuSmoothing() const { return gpuParams_.smoothing; }
    void setGpuSmoothing(double v);
    double gpuWhitening() const { return gpuParams_.whitening; }
    void setGpuWhitening(double v);
    double gpuSharpen() const { return gpuParams_.sharpen; }
    void setGpuSharpen(double v);
    double gpuBrightness() const { return gpuParams_.brightness; }
    void setGpuBrightness(double v);
    double gpuContrast() const { return gpuParams_.contrast; }
    void setGpuContrast(double v);
    double gpuSaturation() const { return gpuParams_.saturation; }
    void setGpuSaturation(double v);
    double gpuExposure() const { return gpuParams_.exposure; }
    void setGpuExposure(double v);
    double gpuTemperature() const { return gpuParams_.temperature; }
    void setGpuTemperature(double v);
    double gpuTint() const { return gpuParams_.tint; }
    void setGpuTint(double v);
    Q_INVOKABLE void resetGpuParams();

    Q_INVOKABLE QString urlToLocalPath(const QUrl& url) const;
    Q_INVOKABLE QString formatTime(double seconds) const { return SegmentModel::formatTime(seconds); }
    Q_INVOKABLE QString defaultOutputPath(const QString& suffix, const QString& ext) const;
    Q_INVOKABLE QUrl defaultOutputUrl(const QString& suffix, const QString& ext) const;
    Q_INVOKABLE QUrl defaultOutputDirUrl() const;
    Q_INVOKABLE QUrl defaultMergeOutputUrl() const;
    Q_INVOKABLE QString fileBaseName(const QString& path) const;
    Q_INVOKABLE void clearLog();
    Q_INVOKABLE void cancelTask();

    Q_INVOKABLE void openVideo(const QString& localPath);
    Q_INVOKABLE void handleDroppedUrls(const QList<QUrl>& urls);
    Q_INVOKABLE void jumpKeyframe(int direction);
    Q_INVOKABLE void setCurrentSegmentIn();
    Q_INVOKABLE void setCurrentSegmentOut();
    Q_INVOKABLE void addSegmentAtPlayhead();
    Q_INVOKABLE void deleteSelectedSegment();

    Q_INVOKABLE void exportSegments(const QString& outputPathOrDir,
                                    bool mergeIntoSingleFile,
                                    bool losslessMode,
                                    const QString& encoder,
                                    int quality,
                                    const QString& bitrateKbps,
                                    bool applyGpuPixel,
                                    const QString& burnSubPath);

    Q_INVOKABLE void addMergeFiles(const QList<QUrl>& urls);
    Q_INVOKABLE void moveMergeFile(int from, int to);
    Q_INVOKABLE void removeMergeFile(int index);
    Q_INVOKABLE void clearMergeFiles();
    Q_INVOKABLE void startMerge(const QString& outputPath, int strategyIndex);

    Q_INVOKABLE void startDemux(const QString& outputDir, bool extractVideo, bool extractAudio);
    Q_INVOKABLE void startMuxAv(const QString& videoPath, const QString& audioPath,
                                const QString& outputPath, bool shortest, bool toAac);

    Q_INVOKABLE void previewSubtitle(const QString& subPath);
    Q_INVOKABLE void startExtractSubtitle(int subRelIndex, const QString& outputPath);
    Q_INVOKABLE void startSoftMuxSubtitle(const QString& subPath, const QString& outputPath, const QString& lang);
    Q_INVOKABLE void startBurnSubtitle(const QString& subPath, const QString& outputPath, bool copyAudio);

    Q_INVOKABLE void addBatchFiles(const QList<QUrl>& urls);
    Q_INVOKABLE void addBatchFolder(const QUrl& folderUrl, const QStringList& extensions);
    Q_INVOKABLE void removeBatchFile(int index);
    Q_INVOKABLE void clearBatchFiles();
    Q_INVOKABLE void startBatchCompress(const QString& outputDir, const QString& bitrateKbps,
                                        bool keepResolution, int targetW, int targetH, bool useNvdec);
    Q_INVOKABLE void startBatchConvertAudio(const QString& outputDir, const QString& targetFmt, const QString& bitrateKbps);
    Q_INVOKABLE void startBatchStripAudio(const QString& outputDir);
    Q_INVOKABLE void startBatchExtractSubtitles(const QString& outputDir, const QString& targetExt);
    Q_INVOKABLE void startBatchAutoSoftMux(const QString& outputDir, const QString& lang);
    Q_INVOKABLE void startBatchCleanVtt(const QString& rootDir);

signals:
    void currentVideoChanged();
    void mediaProbed();
    void keyframesReady();
    void mergeFilesChanged();
    void batchFilesChanged();
    void encoderProbed();
    void settingsChanged();
    void busyChanged();
    void progressChanged();
    void statusChanged();
    void logChanged();
    void gpuParamsChanged();
    void subtitleDropped(const QString& path);
    void taskCompleted(bool success, const QString& message);

private:
    void appendLog(const QString& line);
    void flushLogs();
    void setStatus(const QString& text, const QString& color);
    void pushGpuParamsToPlayer();
    void runBackgroundTask(const QString& statusMsg, std::function<bool(QString*)> work);
    void startEncoderProbeAsync();
    void saveSettings();

    MpvVideoItem* videoItem_ = nullptr;
    FFmpegEngine engine_;
    SegmentModel segments_;

    QString currentVideoPath_;
    MediaProbeInfo currentProbe_;
    QString mediaSummary_;
    QVector<double> keyframes_;

    QStringList mergeFiles_;
    QStringList batchFiles_;

    EncoderProbeResult encoderProbe_;
    QString encoderStatusText_ = "检测编码器中...";
    QString selectedEncoder_ = "auto";
    int quality_ = 19;

    GpuPixelParams gpuParams_;

    std::atomic<bool> shuttingDown_{false};
    std::atomic<bool> busy_{false};
    std::atomic<double> progress_{-1.0};
    std::atomic<bool> cancelFlag_{false};
    std::atomic<bool> probeCancel_{false};
    std::atomic<uint64_t> openGeneration_{0};

    std::thread encoderProbeThread_;
    std::thread workerThread_;
    std::thread probeThread_;

    QString statusText_ = "就绪";
    QString statusColor_ = "#10B981";

    // Batched ring-buffered log queue (flushed at 100ms to prevent UI stutter)
    std::mutex logMutex_;
    QStringList pendingLogs_;
    QStringList logLines_;
    QString logText_;
    QTimer logFlushTimer_;
};
