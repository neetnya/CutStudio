#pragma once

#include <QString>
#include <QStringList>
#include <QVector>
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>

#include "GpuPixelEngine.h"
#include "SegmentModel.h"

struct SubtitleStreamInfo {
    int relativeIndex = 0;
    int globalIndex = 0;
    QString codecName;
    QString language = "und";
    QString title;

    QString displayLabel() const {
        return QString("字幕轨 #%1 (流:%2) [%3] %4 %5")
            .arg(relativeIndex).arg(globalIndex).arg(language, codecName, title).trimmed();
    }
};

struct MediaProbeInfo {
    QString filePath;
    double durationSeconds = 0.0;
    bool hasVideo = false;
    QString videoCodec;
    int width = 0;
    int height = 0;
    QString pixelFormat;
    double fps = 30.0;

    bool hasAudio = false;
    QString audioCodec;
    int sampleRate = 0;
    int channels = 0;

    QVector<SubtitleStreamInfo> subtitleStreams;
};

struct EncoderProbeResult {
    bool nvencAvailable = false;
    QString nvencMessage;
    bool mfAvailable = false;
    QString recommendedEncoder = "libx264";
};

enum class MergeStrategy {
    Auto = 0,
    DemuxerCopy = 1,
    TsRelay = 2,
    UnifiedReencode = 3
};

using LogCallback = std::function<void(const QString&)>;
using ProgressCallback = std::function<void(double)>; // 0.0 .. 1.0, or -1.0 for indeterminate

class FFmpegEngine {
public:
    void setProgressCallback(ProgressCallback cb);
    QString ffmpegPath() const;
    QString ffprobePath() const;
    void setFfmpegPath(const QString& p);
    void setFfprobePath(const QString& p);

    EncoderProbeResult probeEncoders(const std::atomic<bool>* cancel = nullptr);
    MediaProbeInfo probeMedia(const QString& filePath, QString* errorOut = nullptr,
                              const std::atomic<bool>* cancel = nullptr);
    QVector<double> probeKeyframes(const QString& filePath, const std::atomic<bool>& cancel);

    // 1. Multi-segment cutting & export
    bool exportSegments(const QString& inputPath,
                        const QVector<ClipSegment>& segments,
                        const QString& outputPathOrDir,
                        bool mergeIntoSingleFile,
                        bool losslessKeyframeMode,
                        const QString& encoder,
                        int quality,
                        const QString& bitrateKbps,
                        const GpuPixelParams& gpuParams,
                        std::shared_ptr<GpuPixelEngine> gpuEngine,
                        const QString& burnSubPath,
                        const LogCallback& log,
                        const std::atomic<bool>& cancel,
                        QString* errorOut);

    // 2. Smart multi-video merge
    bool mergeVideos(const QStringList& files,
                     const QString& outputPath,
                     MergeStrategy strategy,
                     const QString& encoder,
                     int quality,
                     const LogCallback& log,
                     const std::atomic<bool>& cancel,
                     QString* errorOut);

    // 3. A/V Demux & Mux
    bool demuxAv(const QString& inputPath,
                 const QString& outputDir,
                 bool extractVideo,
                 bool extractAudio,
                 const LogCallback& log,
                 const std::atomic<bool>& cancel,
                 QString* errorOut);

    bool muxAv(const QString& videoPath,
               const QString& audioPath,
               const QString& outputPath,
               bool shortest,
               bool reencodeAudioToAac,
               const LogCallback& log,
               const std::atomic<bool>& cancel,
               QString* errorOut);

    // 4. Subtitles
    bool extractSubtitle(const QString& videoPath,
                         int subRelativeIndex,
                         const QString& outputPath,
                         const LogCallback& log,
                         const std::atomic<bool>& cancel,
                         QString* errorOut);

    bool softMuxSubtitle(const QString& videoPath,
                         const QString& subtitlePath,
                         const QString& outputPath,
                         const QString& language,
                         const LogCallback& log,
                         const std::atomic<bool>& cancel,
                         QString* errorOut);

    bool burnSubtitle(const QString& videoPath,
                      const QString& subtitlePath,
                      const QString& outputPath,
                      const QString& encoder,
                      int quality,
                      bool copyAudio,
                      const LogCallback& log,
                      const std::atomic<bool>& cancel,
                      QString* errorOut);

    // 5. Batch tools
    bool batchCompress(const QStringList& files,
                       const QString& outputDir,
                       const QString& encoder,
                       const QString& bitrateKbps,
                       int quality,
                       bool keepResolution,
                       int targetWidth,
                       int targetHeight,
                       bool useNvdec,
                       const LogCallback& log,
                       const std::atomic<bool>& cancel,
                       QString* errorOut);

    bool batchConvertAudio(const QStringList& files,
                           const QString& outputDir,
                           const QString& targetFormat,
                           const QString& bitrateKbps,
                           const LogCallback& log,
                           const std::atomic<bool>& cancel,
                           QString* errorOut);

    bool batchStripAudio(const QStringList& files,
                         const QString& outputDir,
                         const LogCallback& log,
                         const std::atomic<bool>& cancel,
                         QString* errorOut);

    bool batchExtractSubtitles(const QStringList& files,
                               const QString& outputDir,
                               const QString& targetExt,
                               const LogCallback& log,
                               const std::atomic<bool>& cancel,
                               QString* errorOut);

    bool batchAutoSoftMuxSubtitles(const QStringList& files,
                                   const QString& outputDir,
                                   const QString& language,
                                   const LogCallback& log,
                                   const std::atomic<bool>& cancel,
                                   QString* errorOut);

    int batchCleanWavVttNames(const QString& rootDir, const LogCallback& log, const std::atomic<bool>& cancel);

    static QString audioExtForCodec(const QString& codec);
    static QString subExtForCodec(const QString& codec);
    static QString normalizeBitrate(const QString& raw);

private:
    QString resolveEncoder(const QString& requested);
    void appendVideoEncoderArgs(QStringList& args, const QString& encoder, int quality, const QString& bitrateKbps = {});
    bool runFFmpeg(const QStringList& args, const QString& workingDir,
                   const LogCallback& log, const std::atomic<bool>& cancel, QString* errorOut,
                   double expectedDurationSec = 0.0);
    bool runCapture(const QString& exe, const QStringList& args, QString& stdOut, QString& stdErr,
                    const std::atomic<bool>& cancel);

    bool exportSegmentWithGpuPixel(const QString& inputPath,
                                   const MediaProbeInfo& info,
                                   double startSec,
                                   double endSec,
                                   const QString& outputPath,
                                   const QString& encoder,
                                   int quality,
                                   const QString& bitrateKbps,
                                   const GpuPixelParams& gpuParams,
                                   std::shared_ptr<GpuPixelEngine> gpuEngine,
                                   const QString& burnSubPath,
                                   const LogCallback& log,
                                   const std::atomic<bool>& cancel,
                                   QString* errorOut);

    bool mergeDemuxer(const QStringList& files, const QString& outputPath,
                      const LogCallback& log, const std::atomic<bool>& cancel, QString* errorOut);
    bool mergeViaTs(const QVector<MediaProbeInfo>& infos, const QString& outputPath,
                    const LogCallback& log, const std::atomic<bool>& cancel, QString* errorOut);
    bool mergeUnifiedReencode(const QVector<MediaProbeInfo>& infos, const QString& outputPath,
                              const QString& encoder, int quality,
                              const LogCallback& log, const std::atomic<bool>& cancel, QString* errorOut);

    mutable std::mutex stateMutex_;
    QString ffmpegPath_ = "ffmpeg";
    QString ffprobePath_ = "ffprobe";
    EncoderProbeResult cachedEncoderProbe_;
    bool encoderProbed_ = false;
    ProgressCallback progressCb_;
    void reportProgress(double pct);
};
