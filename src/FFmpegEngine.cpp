#include "FFmpegEngine.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTextStream>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <thread>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#endif

namespace {

QString inv(double v) {
    return QString::number(v, 'f', 3);
}

double parseFps(const QString& s) {
    if (s.isEmpty() || s == "0/0" || s == "N/A") return 0.0;
    if (s.contains('/')) {
        auto parts = s.split('/');
        if (parts.size() == 2) {
            bool ok1 = false, ok2 = false;
            double n = parts[0].toDouble(&ok1);
            double d = parts[1].toDouble(&ok2);
            if (ok1 && ok2 && d > 0) return n / d;
        }
        return 0.0;
    }
    bool ok = false;
    double v = s.toDouble(&ok);
    return ok ? v : 0.0;
}

bool sameFilePath(const QString& a, const QString& b) {
    QString na = QDir::cleanPath(QFileInfo(a).absoluteFilePath());
    QString nb = QDir::cleanPath(QFileInfo(b).absoluteFilePath());
    return na.compare(nb, Qt::CaseInsensitive) == 0;
}

QString safeBatchOutPath(const QString& srcFile, const QString& outputDir,
                         const QString& desiredFileName, const QString& conflictSuffix) {
    QString outPath = QDir(outputDir).filePath(desiredFileName);
    if (sameFilePath(srcFile, outPath)) {
        QFileInfo fi(desiredFileName);
        outPath = QDir(outputDir).filePath(fi.completeBaseName() + conflictSuffix + "." + fi.suffix());
    }
    return outPath;
}

#ifdef _WIN32
std::wstring quoteWinArg(const QString& arg) {
    std::wstring s = arg.toStdWString();
    if (!s.empty() && s.find_first_of(L" \t\n\v\"") == std::wstring::npos) {
        return s;
    }
    std::wstring out;
    out.push_back(L'"');
    for (auto it = s.begin(); ; ++it) {
        size_t numBackslashes = 0;
        while (it != s.end() && *it == L'\\') {
            ++it;
            ++numBackslashes;
        }
        if (it == s.end()) {
            out.append(numBackslashes * 2, L'\\');
            break;
        } else if (*it == L'"') {
            out.append(numBackslashes * 2 + 1, L'\\');
            out.push_back(L'"');
        } else {
            out.append(numBackslashes, L'\\');
            out.push_back(*it);
        }
    }
    out.push_back(L'"');
    return out;
}

class WinFastPipeProcess {
public:
    ~WinFastPipeProcess() { closeAll(); }

    bool start(const QString& exe, const QStringList& args, const QString& workingDir,
               bool wantStdin, bool wantStdout, bool wantStderr, DWORD pipeBufBytes = 4 * 1024 * 1024) {
        SECURITY_ATTRIBUTES sa{};
        sa.nLength = sizeof(sa);
        sa.bInheritHandle = TRUE;

        HANDLE nulHandle = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE,
                                       FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                                       OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        HANDLE childIn = nulHandle;
        HANDLE childOut = nulHandle;
        HANDLE childErr = nulHandle;
        HANDLE parentInWrite = nullptr;
        HANDLE parentOutRead = nullptr;
        HANDLE parentErrRead = nullptr;

        auto cleanupChild = [&]() {
            if (wantStdin && childIn && childIn != nulHandle) CloseHandle(childIn);
            if (wantStdout && childOut && childOut != nulHandle) CloseHandle(childOut);
            if (wantStderr && childErr && childErr != nulHandle) CloseHandle(childErr);
            if (nulHandle && nulHandle != INVALID_HANDLE_VALUE) CloseHandle(nulHandle);
        };

        if (wantStdin) {
            if (!CreatePipe(&childIn, &parentInWrite, &sa, pipeBufBytes)) { cleanupChild(); return false; }
            SetHandleInformation(parentInWrite, HANDLE_FLAG_INHERIT, 0);
        }
        if (wantStdout) {
            if (!CreatePipe(&parentOutRead, &childOut, &sa, pipeBufBytes)) {
                if (parentInWrite) CloseHandle(parentInWrite);
                cleanupChild();
                return false;
            }
            SetHandleInformation(parentOutRead, HANDLE_FLAG_INHERIT, 0);
        }
        if (wantStderr) {
            if (!CreatePipe(&parentErrRead, &childErr, &sa, 65536)) {
                if (parentInWrite) CloseHandle(parentInWrite);
                if (parentOutRead) CloseHandle(parentOutRead);
                cleanupChild();
                return false;
            }
            SetHandleInformation(parentErrRead, HANDLE_FLAG_INHERIT, 0);
        }

        std::wstring cmdLine = quoteWinArg(exe);
        for (const QString& a : args) {
            cmdLine.push_back(L' ');
            cmdLine += quoteWinArg(a);
        }
        std::vector<wchar_t> cmdBuf(cmdLine.begin(), cmdLine.end());
        cmdBuf.push_back(L'\0');

        std::wstring workDirW = workingDir.toStdWString();
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = childIn;
        si.hStdOutput = childOut;
        si.hStdError = childErr;

        PROCESS_INFORMATION pi{};
        BOOL ok = CreateProcessW(nullptr, cmdBuf.data(), nullptr, nullptr, TRUE,
                                 CREATE_NO_WINDOW, nullptr,
                                 workingDir.isEmpty() ? nullptr : workDirW.c_str(),
                                 &si, &pi);
        cleanupChild();
        if (!ok) {
            if (parentInWrite) CloseHandle(parentInWrite);
            if (parentOutRead) CloseHandle(parentOutRead);
            if (parentErrRead) CloseHandle(parentErrRead);
            return false;
        }
        CloseHandle(pi.hThread);
        {
            std::lock_guard<std::mutex> lk(mtx_);
            hProcess_ = pi.hProcess;
            hStdinWrite_ = parentInWrite;
            hStdoutRead_ = parentOutRead;
            hStderrRead_ = parentErrRead;
        }
        return true;
    }

    qint64 readStdoutExact(uint8_t* dst, qint64 len) {
        HANDLE h = hStdoutRead_;
        if (!h) return 0;
        qint64 total = 0;
        while (total < len) {
            DWORD chunk = static_cast<DWORD>(std::min<qint64>(len - total, 1024 * 1024));
            DWORD got = 0;
            if (!ReadFile(h, dst + total, chunk, &got, nullptr) || got == 0) break;
            total += got;
        }
        return total;
    }

    bool writeStdinAll(const uint8_t* src, qint64 len) {
        HANDLE h = hStdinWrite_;
        if (!h) return false;
        qint64 total = 0;
        while (total < len) {
            DWORD chunk = static_cast<DWORD>(std::min<qint64>(len - total, 1024 * 1024));
            DWORD put = 0;
            if (!WriteFile(h, src + total, chunk, &put, nullptr) || put == 0) return false;
            total += put;
        }
        return true;
    }

    QString drainStderrAll() {
        HANDLE h = hStderrRead_;
        if (!h) return {};
        QByteArray out;
        char buf[4096];
        DWORD got = 0;
        while (ReadFile(h, buf, sizeof(buf), &got, nullptr) && got > 0) {
            out.append(buf, static_cast<int>(got));
        }
        return QString::fromUtf8(out).trimmed();
    }

    void closeStdin() {
        std::lock_guard<std::mutex> lk(mtx_);
        if (hStdinWrite_) {
            CloseHandle(hStdinWrite_);
            hStdinWrite_ = nullptr;
        }
    }

    void kill() {
        std::lock_guard<std::mutex> lk(mtx_);
        if (hProcess_) {
            TerminateProcess(hProcess_, 1);
        }
    }

    int waitExitCode(DWORD timeoutMs = INFINITE) {
        HANDLE h = nullptr;
        {
            std::lock_guard<std::mutex> lk(mtx_);
            h = hProcess_;
        }
        if (!h) return -1;
        WaitForSingleObject(h, timeoutMs);
        DWORD code = 1;
        GetExitCodeProcess(h, &code);
        return static_cast<int>(code);
    }

    void closeAll() {
        std::lock_guard<std::mutex> lk(mtx_);
        if (hStdinWrite_) { CloseHandle(hStdinWrite_); hStdinWrite_ = nullptr; }
        if (hStdoutRead_) { CloseHandle(hStdoutRead_); hStdoutRead_ = nullptr; }
        if (hStderrRead_) { CloseHandle(hStderrRead_); hStderrRead_ = nullptr; }
        if (hProcess_) { CloseHandle(hProcess_); hProcess_ = nullptr; }
    }

private:
    std::mutex mtx_;
    HANDLE hProcess_ = nullptr;
    HANDLE hStdinWrite_ = nullptr;
    HANDLE hStdoutRead_ = nullptr;
    HANDLE hStderrRead_ = nullptr;
};
#endif

} // namespace

void FFmpegEngine::setProgressCallback(ProgressCallback cb) {
    std::lock_guard<std::mutex> lock(stateMutex_);
    progressCb_ = std::move(cb);
}

void FFmpegEngine::reportProgress(double pct) {
    ProgressCallback cb;
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        cb = progressCb_;
    }
    if (cb) cb(pct);
}

QString FFmpegEngine::ffmpegPath() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return ffmpegPath_;
}

QString FFmpegEngine::ffprobePath() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return ffprobePath_;
}

void FFmpegEngine::setFfmpegPath(const QString& p) {
    std::lock_guard<std::mutex> lock(stateMutex_);
    ffmpegPath_ = p.trimmed().isEmpty() ? "ffmpeg" : p.trimmed();
    encoderProbed_ = false;
}

void FFmpegEngine::setFfprobePath(const QString& p) {
    std::lock_guard<std::mutex> lock(stateMutex_);
    ffprobePath_ = p.trimmed().isEmpty() ? "ffprobe" : p.trimmed();
}

QString FFmpegEngine::normalizeBitrate(const QString& raw) {
    QString t = raw.trimmed();
    if (t.isEmpty()) return {};
    static const QRegularExpression digitsOnly(QStringLiteral("^\\d+$"));
    if (digitsOnly.match(t).hasMatch()) {
        return t + "k";
    }
    return t;
}

EncoderProbeResult FFmpegEngine::probeEncoders(const std::atomic<bool>* cancel) {
    EncoderProbeResult res;
    std::atomic<bool> localCancel{false};
    const auto& cancelRef = cancel ? *cancel : localCancel;
    const QString exe = ffmpegPath();
    QString out, err;

    QStringList nvArgs = {
        "-hide_banner", "-f", "lavfi", "-i", "testsrc=duration=0.2:size=320x240:rate=15",
        "-c:v", "h264_nvenc", "-preset", "p4", "-f", "null", "-"
    };
    if (runCapture(exe, nvArgs, out, err, cancelRef)) {
        res.nvencAvailable = true;
        res.nvencMessage = "NVENC (h264_nvenc) 可用";
    } else {
        res.nvencAvailable = false;
        for (const QString& line : err.split('\n')) {
            if (line.contains("minimum required Nvidia driver", Qt::CaseInsensitive) ||
                line.contains("does not support the required nvenc", Qt::CaseInsensitive)) {
                res.nvencMessage += line.trimmed() + " ";
            }
        }
        if (res.nvencMessage.isEmpty())
            res.nvencMessage = "NVENC 不可用（驱动不兼容或非 NVIDIA 显卡）";
        res.nvencMessage = res.nvencMessage.trimmed();
    }

    if (cancelRef.load()) return res;

    out.clear(); err.clear();
    QStringList mfArgs = {
        "-hide_banner", "-f", "lavfi", "-i", "testsrc=duration=0.2:size=320x240:rate=15",
        "-c:v", "h264_mf", "-f", "null", "-"
    };
    res.mfAvailable = runCapture(exe, mfArgs, out, err, cancelRef);

    if (res.nvencAvailable) res.recommendedEncoder = "h264_nvenc";
    else if (res.mfAvailable) res.recommendedEncoder = "h264_mf";
    else res.recommendedEncoder = "libx264";

    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        cachedEncoderProbe_ = res;
        encoderProbed_ = true;
    }
    return res;
}

QString FFmpegEngine::resolveEncoder(const QString& requested) {
    EncoderProbeResult probe;
    bool alreadyProbed = false;
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        alreadyProbed = encoderProbed_;
        probe = cachedEncoderProbe_;
    }
    if (!alreadyProbed) probe = probeEncoders();

    if (requested == "auto" || requested.isEmpty()) return probe.recommendedEncoder;
    if (requested == "h264_nvenc" && !probe.nvencAvailable) {
        return probe.mfAvailable ? "h264_mf" : "libx264";
    }
    if (requested == "h264_mf" && !probe.mfAvailable) {
        return "libx264";
    }
    return requested;
}

void FFmpegEngine::appendVideoEncoderArgs(QStringList& args, const QString& encoder,
                                          int quality, const QString& bitrateKbps) {
    const QString enc = resolveEncoder(encoder);
    const int q = std::clamp(quality, 10, 35);
    const QString br = normalizeBitrate(bitrateKbps);
    const bool useBitrate = !br.isEmpty();

    if (enc == "h264_nvenc") {
        args << "-c:v" << "h264_nvenc" << "-preset" << "p4";
        if (useBitrate) args << "-b:v" << br;
        else args << "-rc" << "vbr" << "-cq" << QString::number(q) << "-b:v" << "0";
        args << "-pix_fmt" << "yuv420p";
    } else if (enc == "h264_mf") {
        args << "-c:v" << "h264_mf";
        if (useBitrate) {
            args << "-b:v" << br;
        } else {
            int mfQ = std::clamp(115 - q * 2, 40, 95);
            args << "-rate_control" << "quality" << "-quality" << QString::number(mfQ);
        }
        args << "-pix_fmt" << "yuv420p";
    } else {
        args << "-c:v" << "libx264" << "-preset" << "veryfast";
        if (useBitrate) args << "-b:v" << br;
        else args << "-crf" << QString::number(q);
        args << "-pix_fmt" << "yuv420p";
    }
}

MediaProbeInfo FFmpegEngine::probeMedia(const QString& filePath, QString* errorOut,
                                        const std::atomic<bool>* cancel) {
    MediaProbeInfo info;
    info.filePath = filePath;
    std::atomic<bool> localCancel{false};
    const auto& cancelRef = cancel ? *cancel : localCancel;
    QString out, err;
    QStringList args = {"-v", "error", "-print_format", "json", "-show_streams", "-show_format", filePath};
    if (!runCapture(ffprobePath(), args, out, err, cancelRef)) {
        if (errorOut) *errorOut = err.isEmpty() ? "ffprobe 执行失败" : err;
        return info;
    }

    QJsonDocument doc = QJsonDocument::fromJson(out.toUtf8());
    QJsonObject root = doc.object();
    QJsonObject fmt = root.value("format").toObject();
    if (fmt.contains("duration")) {
        info.durationSeconds = fmt.value("duration").toString().toDouble();
    }

    int subIdx = 0;
    for (const QJsonValue& val : root.value("streams").toArray()) {
        QJsonObject s = val.toObject();
        QString type = s.value("codec_type").toString();
        QString codec = s.value("codec_name").toString();
        int gIdx = s.value("index").toInt();

        if (type == "video" && !info.hasVideo) {
            info.hasVideo = true;
            info.videoCodec = codec;
            info.width = s.value("width").toInt();
            info.height = s.value("height").toInt();
            info.pixelFormat = s.value("pix_fmt").toString();
            QString fpsStr = s.value("avg_frame_rate").toString();
            if (fpsStr.isEmpty() || fpsStr == "0/0") fpsStr = s.value("r_frame_rate").toString();
            info.fps = parseFps(fpsStr);
            if (info.fps <= 0.1 || info.fps > 240.0) info.fps = 30.0;
        } else if (type == "audio" && !info.hasAudio) {
            info.hasAudio = true;
            info.audioCodec = codec;
            info.sampleRate = s.value("sample_rate").toString().toInt();
            info.channels = s.value("channels").toInt();
        } else if (type == "subtitle") {
            QJsonObject tags = s.value("tags").toObject();
            SubtitleStreamInfo sub;
            sub.relativeIndex = subIdx++;
            sub.globalIndex = gIdx;
            sub.codecName = codec;
            sub.language = tags.value("language").toString("und");
            sub.title = tags.value("title").toString();
            info.subtitleStreams.push_back(sub);
        }
    }
    return info;
}

QVector<double> FFmpegEngine::probeKeyframes(const QString& filePath, const std::atomic<bool>& cancel) {
    QVector<double> list;
    QString out, err;
    QStringList args = {
        "-v", "error", "-select_streams", "v:0",
        "-show_entries", "packet=pts_time,flags",
        "-of", "csv=p=0", filePath
    };
    if (!runCapture(ffprobePath(), args, out, err, cancel)) return list;

    for (const QString& line : out.split('\n', Qt::SkipEmptyParts)) {
        if (line.contains('K')) {
            int comma = line.indexOf(',');
            if (comma > 0) {
                bool ok = false;
                double pts = line.left(comma).toDouble(&ok);
                if (ok) list.push_back(pts);
            }
        }
    }
    std::sort(list.begin(), list.end());
    return list;
}

bool FFmpegEngine::exportSegments(const QString& inputPath,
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
                                  QString* errorOut) {
    if (segments.isEmpty()) {
        if (errorOut) *errorOut = "请至少启用一个有效分段。";
        return false;
    }

    MediaProbeInfo info = probeMedia(inputPath, errorOut, &cancel);
    if (cancel.load()) return false;
    const bool applyGpu = gpuParams.hasActiveEffect() && gpuEngine != nullptr;
    const bool hasSub = !burnSubPath.trimmed().isEmpty() && QFileInfo::exists(burnSubPath);

    if (applyGpu) {
        if (losslessKeyframeMode) {
            log("[提示] 已开启 GPUPixel 实时美颜/调色滤镜，自动切换为重编码渲染管线。");
        }
        if (mergeIntoSingleFile) {
            if (segments.size() == 1) {
                return exportSegmentWithGpuPixel(inputPath, info, segments[0].startSeconds, segments[0].endSeconds,
                                                 outputPathOrDir, encoder, quality, bitrateKbps,
                                                 gpuParams, gpuEngine, burnSubPath, log, cancel, errorOut);
            }
            QTemporaryDir tmpDir;
            if (!tmpDir.isValid()) {
                if (errorOut) *errorOut = "无法创建临时目录";
                return false;
            }
            QStringList parts;
            for (int i = 0; i < segments.size(); ++i) {
                QString partPath = tmpDir.filePath(QString("gp_seg_%1.mp4").arg(i, 3, 10, QChar('0')));
                log(QString("[GPUPixel] 渲染分段 %1/%2...").arg(i + 1).arg(segments.size()));
                if (!exportSegmentWithGpuPixel(inputPath, info, segments[i].startSeconds, segments[i].endSeconds,
                                               partPath, encoder, quality, bitrateKbps,
                                               gpuParams, gpuEngine, burnSubPath, log, cancel, errorOut)) {
                    return false;
                }
                parts << partPath;
            }
            return mergeDemuxer(parts, outputPathOrDir, log, cancel, errorOut);
        } else {
            QDir().mkpath(outputPathOrDir);
            QString stem = QFileInfo(inputPath).completeBaseName();
            for (int i = 0; i < segments.size(); ++i) {
                QString outPath = QDir(outputPathOrDir).filePath(QString("%1_seg%2.mp4").arg(stem).arg(i + 1, 2, 10, QChar('0')));
                log(QString("[GPUPixel] 导出分段 %1/%2 -> %3").arg(i + 1).arg(segments.size()).arg(outPath));
                if (!exportSegmentWithGpuPixel(inputPath, info, segments[i].startSeconds, segments[i].endSeconds,
                                               outPath, encoder, quality, bitrateKbps,
                                               gpuParams, gpuEngine, burnSubPath, log, cancel, errorOut)) {
                    return false;
                }
            }
            return true;
        }
    }

    // Standard FFmpeg path (no GPUPixel)
    QTemporaryDir subTmpDir;
    QString workingDir;
    QString subFilterAtom;
    if (hasSub) {
        QString subExt = QFileInfo(burnSubPath).suffix().toLower();
        QString safeSub = "input_sub." + (subExt == "ass" || subExt == "ssa" || subExt == "srt" || subExt == "vtt" ? subExt : "srt");
        QFile::copy(burnSubPath, subTmpDir.filePath(safeSub));
        workingDir = subTmpDir.path();
        subFilterAtom = (subExt == "ass" || subExt == "ssa") ? QString("ass=%1").arg(safeSub) : QString("subtitles=%1").arg(safeSub);
    }

    if (mergeIntoSingleFile) {
        if (losslessKeyframeMode && !hasSub) {
            if (segments.size() == 1) {
                const auto& seg = segments[0];
                double dur = std::max(0.1, seg.endSeconds - seg.startSeconds);
                log("[模式] 单段极速无损直出...");
                QStringList args = {
                    "-y", "-ss", inv(seg.startSeconds), "-i", inputPath,
                    "-t", inv(dur), "-c", "copy", "-avoid_negative_ts", "make_zero",
                    outputPathOrDir
                };
                return runFFmpeg(args, {}, log, cancel, errorOut, dur);
            } else {
                log(QString("[模式] 多段极速无损裁剪并拼接（共 %1 段）...").arg(segments.size()));
                QTemporaryDir tmpDir;
                QStringList partFiles;
                QString ext = "." + QFileInfo(inputPath).suffix();
                for (int i = 0; i < segments.size(); ++i) {
                    const auto& seg = segments[i];
                    double dur = std::max(0.1, seg.endSeconds - seg.startSeconds);
                    QString partPath = tmpDir.filePath(QString("seg_%1%2").arg(i, 3, 10, QChar('0')).arg(ext));
                    QStringList args = {
                        "-y", "-ss", inv(seg.startSeconds), "-i", inputPath,
                        "-t", inv(dur), "-c", "copy", "-avoid_negative_ts", "make_zero", partPath
                    };
                    if (!runFFmpeg(args, {}, log, cancel, errorOut)) return false;
                    partFiles << partPath;
                }
                return mergeDemuxer(partFiles, outputPathOrDir, log, cancel, errorOut);
            }
        } else {
            const QString enc = resolveEncoder(encoder);
            log(QString("[模式] 精准重编码合并（共 %1 段，编码器: %2）...").arg(segments.size()).arg(enc));

            QStringList filterParts;
            QString concatIn;
            for (int i = 0; i < segments.size(); ++i) {
                const auto& seg = segments[i];
                // Place subtitle filter BETWEEN trim and setpts=PTS-STARTPTS so subtitle timestamps
                // stay aligned with the original video PTS even when startSeconds > 0!
                if (!subFilterAtom.isEmpty()) {
                    filterParts << QString("[0:v]trim=start=%1:end=%2,%3,setpts=PTS-STARTPTS[v%4]")
                                       .arg(inv(seg.startSeconds), inv(seg.endSeconds), subFilterAtom).arg(i);
                } else {
                    filterParts << QString("[0:v]trim=start=%1:end=%2,setpts=PTS-STARTPTS[v%3]")
                                       .arg(inv(seg.startSeconds), inv(seg.endSeconds)).arg(i);
                }
                if (info.hasAudio) {
                    filterParts << QString("[0:a]atrim=start=%1:end=%2,asetpts=PTS-STARTPTS[a%3]")
                                       .arg(inv(seg.startSeconds), inv(seg.endSeconds)).arg(i);
                    concatIn += QString("[v%1][a%1]").arg(i);
                } else {
                    concatIn += QString("[v%1]").arg(i);
                }
            }

            QStringList args = {"-y", "-i", QFileInfo(inputPath).absoluteFilePath()};
            if (info.hasAudio) {
                filterParts << QString("%1concat=n=%2:v=1:a=1[outv][outa]").arg(concatIn).arg(segments.size());
                args << "-filter_complex" << filterParts.join(';') << "-map" << "[outv]" << "-map" << "[outa]";
            } else {
                filterParts << QString("%1concat=n=%2:v=1:a=0[outv]").arg(concatIn).arg(segments.size());
                args << "-filter_complex" << filterParts.join(';') << "-map" << "[outv]";
            }

            double totalDur = 0.0;
            for (const auto& s : segments) totalDur += std::max(0.1, s.endSeconds - s.startSeconds);
            appendVideoEncoderArgs(args, enc, quality, bitrateKbps);
            if (info.hasAudio) args << "-c:a" << "aac" << "-b:a" << "192k";
            args << "-movflags" << "+faststart" << QFileInfo(outputPathOrDir).absoluteFilePath();
            return runFFmpeg(args, workingDir, log, cancel, errorOut, totalDur);
        }
    } else {
        QDir().mkpath(outputPathOrDir);
        QString stem = QFileInfo(inputPath).completeBaseName();
        QString ext = (losslessKeyframeMode && !hasSub) ? ("." + QFileInfo(inputPath).suffix()) : ".mp4";
        for (int i = 0; i < segments.size(); ++i) {
            const auto& seg = segments[i];
            double dur = std::max(0.1, seg.endSeconds - seg.startSeconds);
            QString outPath = QDir(outputPathOrDir).filePath(QString("%1_seg%2%3").arg(stem).arg(i + 1, 2, 10, QChar('0')).arg(ext));
            QStringList args = {"-y", "-ss", inv(seg.startSeconds), "-i", QFileInfo(inputPath).absoluteFilePath(), "-t", inv(dur)};
            if (losslessKeyframeMode && !hasSub) {
                args << "-c" << "copy" << "-avoid_negative_ts" << "make_zero";
            } else {
                if (!subFilterAtom.isEmpty()) {
                    // Shift PTS to original segment start before burning subtitles, then reset to 0
                    args << "-vf" << QString("setpts=PTS+%1/TB,%2,setpts=PTS-STARTPTS").arg(inv(seg.startSeconds), subFilterAtom);
                }
                appendVideoEncoderArgs(args, encoder, quality, bitrateKbps);
                if (info.hasAudio) args << "-c:a" << "aac" << "-b:a" << "192k";
                args << "-movflags" << "+faststart";
            }
            args << QFileInfo(outPath).absoluteFilePath();
            if (!runFFmpeg(args, hasSub ? workingDir : QString(), log, cancel, errorOut)) return false;
            log(QString("[完成] 分段 %1/%2 已保存: %3").arg(i + 1).arg(segments.size()).arg(outPath));
        }
        return true;
    }
}

bool FFmpegEngine::exportSegmentWithGpuPixel(const QString& inputPath,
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
                                             QString* errorOut) {
    const int w = std::max(4, (info.width > 0 ? info.width : 1920) & ~3);
    const int h = std::max(2, (info.height > 0 ? info.height : 1080) & ~1);
    const double fps = info.fps > 0.1 ? info.fps : 30.0;
    const double dur = std::max(0.1, endSec - startSec);
    const qint64 rgbaBytes = static_cast<qint64>(w) * static_cast<qint64>(h) * 4;
    const qint64 i420Bytes = static_cast<qint64>(w) * static_cast<qint64>(h) * 3 / 2;
    const double totalFramesEst = std::max(1.0, dur * fps);

    const QString exe = ffmpegPath();
    const QString enc = resolveEncoder(encoder);
    log(QString("[GPUPixel 导出] %1x%2 @ %3fps | GPU-I420 3级并行管线 | 编码器: %4")
            .arg(w).arg(h).arg(fps, 0, 'f', 2).arg(enc));

    QTemporaryDir subTmpDir;
    QString encWorkingDir;
    QString vfSub;
    if (!burnSubPath.trimmed().isEmpty() && QFileInfo::exists(burnSubPath)) {
        QString subExt = QFileInfo(burnSubPath).suffix().toLower();
        QString safeSub = "input_sub." + (subExt == "ass" || subExt == "ssa" || subExt == "srt" || subExt == "vtt" ? subExt : "srt");
        QFile::copy(burnSubPath, subTmpDir.filePath(safeSub));
        encWorkingDir = subTmpDir.path();
        QString atom = (subExt == "ass" || subExt == "ssa") ? QString("ass=%1").arg(safeSub) : QString("subtitles=%1").arg(safeSub);
        vfSub = QString("setpts=PTS+%1/TB,%2,setpts=PTS-STARTPTS").arg(inv(startSec), atom);
    }

    QStringList decArgs = {
        "-hide_banner", "-loglevel", "error", "-threads", "0",
        "-ss", inv(startSec), "-t", inv(dur),
        "-i", QFileInfo(inputPath).absoluteFilePath()
    };
    if (w != info.width || h != info.height) {
        decArgs << "-vf" << QString("scale=%1:%2:flags=fast_bilinear").arg(w).arg(h);
    } else {
        decArgs << "-sws_flags" << "fast_bilinear";
    }
    decArgs << "-f" << "rawvideo" << "-pix_fmt" << "rgba" << "-";

    QStringList encArgs = {
        "-hide_banner", "-loglevel", "warning", "-y",
        "-f", "rawvideo", "-pix_fmt", "yuv420p",
        "-s", QString("%1x%2").arg(w).arg(h),
        "-r", QString::number(fps, 'f', 3),
        "-i", "-"
    };
    if (info.hasAudio) {
        encArgs << "-ss" << inv(startSec) << "-t" << inv(dur) << "-i" << QFileInfo(inputPath).absoluteFilePath();
        encArgs << "-map" << "0:v:0" << "-map" << "1:a:0?";
    } else {
        encArgs << "-map" << "0:v:0";
    }
    if (!vfSub.isEmpty()) {
        encArgs << "-vf" << vfSub;
    }
    appendVideoEncoderArgs(encArgs, enc, quality, bitrateKbps);
    if (info.hasAudio) encArgs << "-c:a" << "aac" << "-b:a" << "192k" << "-shortest";
    encArgs << "-movflags" << "+faststart" << QFileInfo(outputPath).absoluteFilePath();

    // Bounded thread-safe frame queues with buffer recycling (zero per-frame heap alloc)
    struct FrameQueue {
        std::mutex mtx;
        std::condition_variable cvNotEmpty;
        std::condition_variable cvNotFull;
        std::deque<std::vector<uint8_t>> q;
        bool closed = false;
        size_t maxSize = 4;

        bool push(std::vector<uint8_t>&& buf, const std::atomic<bool>& cancelFlag) {
            std::unique_lock<std::mutex> lk(mtx);
            while (q.size() >= maxSize && !closed && !cancelFlag.load()) {
                cvNotFull.wait_for(lk, std::chrono::milliseconds(30));
            }
            if (closed || cancelFlag.load()) return false;
            q.push_back(std::move(buf));
            cvNotEmpty.notify_one();
            return true;
        }

        bool pop(std::vector<uint8_t>& out, const std::atomic<bool>& cancelFlag) {
            std::unique_lock<std::mutex> lk(mtx);
            while (q.empty() && !closed && !cancelFlag.load()) {
                cvNotEmpty.wait_for(lk, std::chrono::milliseconds(30));
            }
            if (q.empty() || cancelFlag.load()) return false;
            out = std::move(q.front());
            q.pop_front();
            cvNotFull.notify_one();
            return true;
        }

        void close() {
            {
                std::lock_guard<std::mutex> lk(mtx);
                closed = true;
            }
            cvNotEmpty.notify_all();
            cvNotFull.notify_all();
        }
    };

    FrameQueue decodedQ;
    FrameQueue encodedQ;
    std::mutex rgbaPoolMtx, i420PoolMtx;
    std::vector<std::vector<uint8_t>> rgbaPool, i420Pool;

    auto borrowRgba = [&]() -> std::vector<uint8_t> {
        std::lock_guard<std::mutex> lk(rgbaPoolMtx);
        if (!rgbaPool.empty()) {
            auto b = std::move(rgbaPool.back());
            rgbaPool.pop_back();
            return b;
        }
        return std::vector<uint8_t>(static_cast<size_t>(rgbaBytes));
    };
    auto returnRgba = [&](std::vector<uint8_t>&& b) {
        std::lock_guard<std::mutex> lk(rgbaPoolMtx);
        if (rgbaPool.size() < 6) rgbaPool.push_back(std::move(b));
    };
    auto borrowI420 = [&]() -> std::vector<uint8_t> {
        std::lock_guard<std::mutex> lk(i420PoolMtx);
        if (!i420Pool.empty()) {
            auto b = std::move(i420Pool.back());
            i420Pool.pop_back();
            return b;
        }
        return std::vector<uint8_t>(static_cast<size_t>(i420Bytes));
    };
    auto returnI420 = [&](std::vector<uint8_t>&& b) {
        std::lock_guard<std::mutex> lk(i420PoolMtx);
        if (i420Pool.size() < 6) i420Pool.push_back(std::move(b));
    };

    std::atomic<bool> pipelineErr{false};
    std::atomic<bool> pipelineDone{false};
    std::atomic<qint64> encodedFrames{0};
    QString encErrText;
    int encExitCode = 0;

    auto tStart = std::chrono::steady_clock::now();

    WinFastPipeProcess decProc;
    WinFastPipeProcess encProc;
    if (!decProc.start(exe, decArgs, {}, false, true, false, 4 * 1024 * 1024)) {
        if (errorOut) *errorOut = "无法启动 FFmpeg 解码进程";
        return false;
    }
    if (!encProc.start(exe, encArgs, encWorkingDir, true, false, true, 4 * 1024 * 1024)) {
        decProc.kill();
        decProc.waitExitCode(2000);
        if (errorOut) *errorOut = "无法启动 FFmpeg 编码进程";
        return false;
    }

    // Drain encoder stderr on a tiny helper thread so it never blocks the 64KB stderr pipe
    std::thread encErrThread([&]() {
        encErrText = encProc.drainStderrAll();
    });

    // Stage 1: Decoder Thread (direct 4MB Win32 pipe ReadFile, zero QProcess overhead)
    std::thread decThread([&]() {
        while (!cancel.load() && !pipelineErr.load()) {
            auto buf = borrowRgba();
            qint64 got = decProc.readStdoutExact(buf.data(), rgbaBytes);
            if (got < rgbaBytes) {
                returnRgba(std::move(buf));
                break;
            }
            if (!decodedQ.push(std::move(buf), cancel)) break;
        }
        decodedQ.close();
    });

    // Stage 2: GPUPixel + GPU-side SinkRawYuv I420 Thread
    std::thread gpuThread([&]() {
        std::vector<uint8_t> inBuf;
        while (!cancel.load() && !pipelineErr.load() && decodedQ.pop(inBuf, cancel)) {
            auto outBuf = borrowI420();
            if (!gpuEngine->processRgbaToI420Frame(inBuf.data(), w, h, gpuParams, outBuf)) {
                pipelineErr.store(true);
                returnRgba(std::move(inBuf));
                break;
            }
            returnRgba(std::move(inBuf));
            if (!encodedQ.push(std::move(outBuf), cancel)) break;
        }
        encodedQ.close();
    });

    // Stage 3: Encoder Thread (direct 4MB Win32 pipe WriteFile to HW encoder)
    std::thread encThread([&]() {
        auto lastLogTime = std::chrono::steady_clock::now();
        std::vector<uint8_t> yuvBuf;
        while (!cancel.load() && !pipelineErr.load() && encodedQ.pop(yuvBuf, cancel)) {
            if (!encProc.writeStdinAll(yuvBuf.data(), i420Bytes)) {
                pipelineErr.store(true);
                returnI420(std::move(yuvBuf));
                break;
            }
            returnI420(std::move(yuvBuf));

            qint64 f = ++encodedFrames;
            if (f % 5 == 0) {
                reportProgress(std::clamp(static_cast<double>(f) / totalFramesEst, 0.0, 0.99));
            }
            auto now = std::chrono::steady_clock::now();
            if (std::chrono::duration_cast<std::chrono::milliseconds>(now - lastLogTime).count() >= 1000) {
                lastLogTime = now;
                double elapsed = std::max(0.1, std::chrono::duration<double>(now - tStart).count());
                double speedFps = static_cast<double>(f) / elapsed;
                double pct = std::clamp(static_cast<double>(f) / totalFramesEst, 0.0, 0.999) * 100.0;
                log(QString("[GPUPixel] 进度 %1% | 已渲染 %2/%3 帧 | 速度 %4 fps")
                        .arg(pct, 0, 'f', 1).arg(f).arg(static_cast<qint64>(std::llround(totalFramesEst))).arg(speedFps, 0, 'f', 1));
            }
        }
        encProc.closeStdin();
        pipelineDone.store(true);
    });

    // Cancel watcher: if user hits Stop, immediately terminate child processes to unblock ReadFile/WriteFile in <20ms
    while (!pipelineDone.load()) {
        if (cancel.load() || pipelineErr.load()) {
            decProc.kill();
            encProc.kill();
            decodedQ.close();
            encodedQ.close();
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }

    decThread.join();
    gpuThread.join();
    encThread.join();

    if (cancel.load() || pipelineErr.load()) {
        decProc.kill();
        encProc.kill();
    }
    decProc.waitExitCode(3000);
    encExitCode = encProc.waitExitCode(cancel.load() ? 3000 : INFINITE);
    encErrThread.join();
    if (!encErrText.isEmpty()) log(encErrText);
    decProc.closeAll();
    encProc.closeAll();

    if (cancel.load()) {
        if (errorOut) *errorOut = "任务已中止。";
        return false;
    }
    if (pipelineErr.load() || encExitCode != 0) {
        if (errorOut) *errorOut = QString("GPUPixel 导出编码失败 (退出码 %1): %2").arg(encExitCode).arg(encErrText);
        return false;
    }

    double totalSec = std::max(0.1, std::chrono::duration<double>(std::chrono::steady_clock::now() - tStart).count());
    log(QString("[完成] GPUPixel 渲染导出完成（共 %1 帧，平均 %2 fps）: %3")
            .arg(encodedFrames.load()).arg(encodedFrames.load() / totalSec, 0, 'f', 1).arg(outputPath));
    return true;
}

bool FFmpegEngine::mergeVideos(const QStringList& files,
                               const QString& outputPath,
                               MergeStrategy strategy,
                               const QString& encoder,
                               int quality,
                               const LogCallback& log,
                               const std::atomic<bool>& cancel,
                               QString* errorOut) {
    if (files.size() < 2) {
        if (errorOut) *errorOut = "请至少添加 2 个视频文件。";
        return false;
    }

    log(QString("[预检] 正在扫描 %1 个视频参数...").arg(files.size()));
    QVector<MediaProbeInfo> infos;
    for (int i = 0; i < files.size(); ++i) {
        if (cancel.load()) return false;
        MediaProbeInfo p = probeMedia(files[i], errorOut, &cancel);
        infos.push_back(p);
        log(QString("  #%1 %2: %3 %4x%5 %6fps %7 | 音频: %8")
                .arg(i + 1)
                .arg(QFileInfo(p.filePath).fileName())
                .arg(p.videoCodec).arg(p.width).arg(p.height)
                .arg(p.fps, 0, 'f', 2).arg(p.pixelFormat)
                .arg(p.hasAudio ? QString("%1 %2Hz %3ch").arg(p.audioCodec).arg(p.sampleRate).arg(p.channels) : "无"));
    }

    MergeStrategy chosen = strategy;
    if (strategy == MergeStrategy::Auto) {
        const auto& b = infos[0];
        bool sameVideo = std::all_of(infos.begin(), infos.end(), [&](const MediaProbeInfo& x) {
            return x.videoCodec == b.videoCodec && x.width == b.width && x.height == b.height &&
                   x.pixelFormat == b.pixelFormat && std::abs(x.fps - b.fps) < 0.05;
        });
        bool sameAudio = std::all_of(infos.begin(), infos.end(), [&](const MediaProbeInfo& x) {
            return x.hasAudio == b.hasAudio && x.audioCodec == b.audioCodec &&
                   x.sampleRate == b.sampleRate && x.channels == b.channels;
        });
        bool sameH26x = std::all_of(infos.begin(), infos.end(), [&](const MediaProbeInfo& x) {
            return x.videoCodec == b.videoCodec && (x.videoCodec == "h264" || x.videoCodec == "hevc") &&
                   x.width == b.width && x.height == b.height;
        });

        if (sameVideo && sameAudio) {
            chosen = MergeStrategy::DemuxerCopy;
            log("[决策] 参数完全一致 -> 无损直连 (concat demuxer)");
        } else if (sameH26x && sameAudio) {
            chosen = MergeStrategy::TsRelay;
            log("[决策] 同为 H.264/H.265 且分辨率/音频一致 -> TS 中转无损合并");
        } else {
            chosen = MergeStrategy::UnifiedReencode;
            log(QString("[决策] 规格不一致 -> 统一规格重编码 (%1)").arg(resolveEncoder(encoder)));
        }
    }

    switch (chosen) {
    case MergeStrategy::DemuxerCopy:
        return mergeDemuxer(files, outputPath, log, cancel, errorOut);
    case MergeStrategy::TsRelay:
        return mergeViaTs(infos, outputPath, log, cancel, errorOut);
    default:
        return mergeUnifiedReencode(infos, outputPath, encoder, quality, log, cancel, errorOut);
    }
}

bool FFmpegEngine::mergeDemuxer(const QStringList& files, const QString& outputPath,
                                const LogCallback& log, const std::atomic<bool>& cancel, QString* errorOut) {
    QTemporaryDir tmpDir;
    QString listFile = tmpDir.filePath("list.txt");
    QFile f(listFile);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (errorOut) *errorOut = "无法写入 concat 列表文件";
        return false;
    }
    QTextStream ts(&f);
    for (const QString& path : files) {
        QString safe = QFileInfo(path).absoluteFilePath().replace('\\', '/').replace("'", "'\\''");
        ts << "file '" << safe << "'\n";
    }
    f.close();

    QStringList args = {"-y", "-f", "concat", "-safe", "0", "-i", listFile, "-c", "copy", "-movflags", "+faststart", outputPath};
    return runFFmpeg(args, {}, log, cancel, errorOut);
}

bool FFmpegEngine::mergeViaTs(const QVector<MediaProbeInfo>& infos, const QString& outputPath,
                              const LogCallback& log, const std::atomic<bool>& cancel, QString* errorOut) {
    QTemporaryDir tmpDir;
    QStringList tsFiles;
    for (int i = 0; i < infos.size(); ++i) {
        const auto& info = infos[i];
        QString tsPath = tmpDir.filePath(QString("part_%1.ts").arg(i, 3, 10, QChar('0')));
        QStringList args = {
            "-y", "-i", info.filePath, "-map", "0", "-c", "copy",
            "-fflags", "+genpts", "-avoid_negative_ts", "make_zero"
        };
        if (info.videoCodec == "h264") args << "-bsf:v" << "h264_mp4toannexb";
        else if (info.videoCodec == "hevc") args << "-bsf:v" << "hevc_mp4toannexb";
        args << "-f" << "mpegts" << tsPath;
        if (!runFFmpeg(args, {}, log, cancel, errorOut)) return false;
        tsFiles << tsPath;
    }

    QString listFile = tmpDir.filePath("ts_list.txt");
    QFile f(listFile);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) return false;
    QTextStream ts(&f);
    for (const QString& p : tsFiles) {
        ts << "file '" << QString(p).replace('\\', '/') << "'\n";
    }
    f.close();

    QStringList mergeArgs = {"-y", "-f", "concat", "-safe", "0", "-i", listFile, "-c", "copy"};
    if (infos[0].hasAudio && infos[0].audioCodec == "aac") {
        mergeArgs << "-bsf:a" << "aac_adtstoasc";
    }
    mergeArgs << "-movflags" << "+faststart" << outputPath;
    return runFFmpeg(mergeArgs, {}, log, cancel, errorOut);
}

bool FFmpegEngine::mergeUnifiedReencode(const QVector<MediaProbeInfo>& infos, const QString& outputPath,
                                        const QString& encoder, int quality,
                                        const LogCallback& log, const std::atomic<bool>& cancel, QString* errorOut) {
    int targetW = infos[0].width > 0 ? infos[0].width : 1920;
    int targetH = infos[0].height > 0 ? infos[0].height : 1080;
    targetW += targetW % 2;
    targetH += targetH % 2;
    double targetFps = infos[0].fps > 0.1 ? infos[0].fps : 30.0;
    bool anyAudio = std::any_of(infos.begin(), infos.end(), [](const MediaProbeInfo& x) { return x.hasAudio; });

    QStringList args = {"-y"};
    for (const auto& info : infos) args << "-i" << info.filePath;

    QStringList filters;
    QString concatIn;
    for (int i = 0; i < infos.size(); ++i) {
        filters << QString("[%1:v]scale=%2:%3:force_original_aspect_ratio=decrease,"
                           "pad=%2:%3:(ow-iw)/2:(oh-ih)/2,setsar=1,fps=%4,format=yuv420p[v%1]")
                       .arg(i).arg(targetW).arg(targetH).arg(inv(targetFps));
        if (anyAudio) {
            if (infos[i].hasAudio) {
                filters << QString("[%1:a]aresample=48000,aformat=sample_rates=48000:channel_layouts=stereo[a%1]").arg(i);
            } else {
                // Explicitly bound anullsrc duration to clip duration to prevent infinite encoding!
                double clipDur = std::max(0.1, infos[i].durationSeconds);
                filters << QString("anullsrc=channel_layout=stereo:sample_rate=48000:d=%1[a%2]").arg(inv(clipDur)).arg(i);
            }
            concatIn += QString("[v%1][a%1]").arg(i);
        } else {
            concatIn += QString("[v%1]").arg(i);
        }
    }

    if (anyAudio) {
        filters << QString("%1concat=n=%2:v=1:a=1[outv][outa]").arg(concatIn).arg(infos.size());
        args << "-filter_complex" << filters.join(';') << "-map" << "[outv]" << "-map" << "[outa]";
    } else {
        filters << QString("%1concat=n=%2:v=1:a=0[outv]").arg(concatIn).arg(infos.size());
        args << "-filter_complex" << filters.join(';') << "-map" << "[outv]";
    }

    double totalDur = 0.0;
    for (const auto& x : infos) totalDur += std::max(0.0, x.durationSeconds);
    appendVideoEncoderArgs(args, encoder, quality);
    if (anyAudio) args << "-c:a" << "aac" << "-b:a" << "192k";
    args << "-movflags" << "+faststart" << outputPath;
    return runFFmpeg(args, {}, log, cancel, errorOut, totalDur);
}

bool FFmpegEngine::demuxAv(const QString& inputPath, const QString& outputDir,
                           bool extractVideo, bool extractAudio,
                           const LogCallback& log, const std::atomic<bool>& cancel, QString* errorOut) {
    MediaProbeInfo info = probeMedia(inputPath, errorOut, &cancel);
    if (cancel.load()) return false;
    QDir().mkpath(outputDir);
    QString stem = QFileInfo(inputPath).completeBaseName();
    QString ext = "." + QFileInfo(inputPath).suffix();

    if (extractVideo && info.hasVideo) {
        QString outVid = QDir(outputDir).filePath(stem + "_video_only" + ext);
        if (!runFFmpeg({"-y", "-i", inputPath, "-an", "-sn", "-c:v", "copy", outVid}, {}, log, cancel, errorOut))
            return false;
        log("[完成] 纯视频已保存: " + outVid);
    }
    if (extractAudio && info.hasAudio) {
        QString aExt = audioExtForCodec(info.audioCodec);
        QString outAud = QDir(outputDir).filePath(stem + "_audio_only" + aExt);
        if (!runFFmpeg({"-y", "-i", inputPath, "-vn", "-sn", "-c:a", "copy", outAud}, {}, log, cancel, errorOut))
            return false;
        log("[完成] 纯音频已保存: " + outAud);
    }
    return true;
}

bool FFmpegEngine::muxAv(const QString& videoPath, const QString& audioPath, const QString& outputPath,
                         bool shortest, bool reencodeAudioToAac,
                         const LogCallback& log, const std::atomic<bool>& cancel, QString* errorOut) {
    QStringList args = {"-y", "-i", videoPath, "-i", audioPath, "-map", "0:v:0", "-map", "1:a:0", "-c:v", "copy"};
    if (reencodeAudioToAac) args << "-c:a" << "aac" << "-b:a" << "192k";
    else args << "-c:a" << "copy";
    if (shortest) args << "-shortest";
    args << outputPath;
    return runFFmpeg(args, {}, log, cancel, errorOut);
}

bool FFmpegEngine::extractSubtitle(const QString& videoPath, int subRelativeIndex, const QString& outputPath,
                                   const LogCallback& log, const std::atomic<bool>& cancel, QString* errorOut) {
    return runFFmpeg({"-y", "-i", videoPath, "-map", QString("0:s:%1").arg(subRelativeIndex), outputPath},
                     {}, log, cancel, errorOut);
}

bool FFmpegEngine::softMuxSubtitle(const QString& videoPath, const QString& subtitlePath,
                                   const QString& outputPath, const QString& language,
                                   const LogCallback& log, const std::atomic<bool>& cancel, QString* errorOut) {
    QString ext = QFileInfo(outputPath).suffix().toLower();
    QString subCodec = (ext == "mp4" || ext == "m4v" || ext == "mov") ? "mov_text" : "copy";
    QString lang = language.trimmed().isEmpty() ? "chi" : language.trimmed();
    QStringList args = {
        "-y", "-i", videoPath, "-i", subtitlePath,
        "-map", "0:v", "-map", "0:a?", "-map", "1:0",
        "-c:v", "copy", "-c:a", "copy", "-c:s", subCodec,
        "-metadata:s:s:0", "language=" + lang, outputPath
    };
    return runFFmpeg(args, {}, log, cancel, errorOut);
}

bool FFmpegEngine::burnSubtitle(const QString& videoPath, const QString& subtitlePath, const QString& outputPath,
                                const QString& encoder, int quality, bool copyAudio,
                                const LogCallback& log, const std::atomic<bool>& cancel, QString* errorOut) {
    QTemporaryDir tmpDir;
    QString subExt = QFileInfo(subtitlePath).suffix().toLower();
    QString safeName = "input_sub." + (subExt == "ass" || subExt == "ssa" || subExt == "srt" || subExt == "vtt" ? subExt : "srt");
    QFile::copy(subtitlePath, tmpDir.filePath(safeName));

    MediaProbeInfo info = probeMedia(videoPath, nullptr, &cancel);
    QString vf = (subExt == "ass" || subExt == "ssa") ? ("ass=" + safeName) : ("subtitles=" + safeName);
    QStringList args = {"-y", "-i", QFileInfo(videoPath).absoluteFilePath(), "-vf", vf};
    appendVideoEncoderArgs(args, encoder, quality);
    if (copyAudio) args << "-c:a" << "copy";
    else args << "-c:a" << "aac" << "-b:a" << "192k";
    args << "-movflags" << "+faststart" << QFileInfo(outputPath).absoluteFilePath();
    return runFFmpeg(args, tmpDir.path(), log, cancel, errorOut, info.durationSeconds);
}

// =========================================================================
// Batch Tools (with same-path overwrite protection)
// =========================================================================
bool FFmpegEngine::batchCompress(const QStringList& files, const QString& outputDir,
                                 const QString& encoder, const QString& bitrateKbps, int quality,
                                 bool keepResolution, int targetWidth, int targetHeight, bool useNvdec,
                                 const LogCallback& log, const std::atomic<bool>& cancel, QString* errorOut) {
    QDir().mkpath(outputDir);
    const QString enc = resolveEncoder(encoder);
    for (int i = 0; i < files.size(); ++i) {
        if (cancel.load()) return false;
        const QString& f = files[i];
        QString outPath = safeBatchOutPath(f, outputDir, QFileInfo(f).completeBaseName() + ".mp4", "_compressed");
        log(QString("[批量压缩 %1/%2] %3 -> %4").arg(i + 1).arg(files.size()).arg(QFileInfo(f).fileName(), QFileInfo(outPath).fileName()));

        QStringList args = {"-y"};
        if (useNvdec && enc == "h264_nvenc") args << "-hwaccel" << "nvdec";
        args << "-i" << f;
        if (!keepResolution && targetWidth > 0 && targetHeight > 0) {
            args << "-vf" << QString("scale=%1:%2:force_original_aspect_ratio=decrease,pad=%1:%2:(ow-iw)/2:(oh-ih)/2").arg(targetWidth).arg(targetHeight);
        }
        appendVideoEncoderArgs(args, enc, quality, bitrateKbps);
        args << "-c:a" << "copy" << "-movflags" << "+faststart" << outPath;
        if (!runFFmpeg(args, {}, log, cancel, errorOut)) return false;
        reportProgress(static_cast<double>(i + 1) / static_cast<double>(files.size()));
    }
    return true;
}

bool FFmpegEngine::batchConvertAudio(const QStringList& files, const QString& outputDir,
                                     const QString& targetFormat, const QString& bitrateKbps,
                                     const LogCallback& log, const std::atomic<bool>& cancel, QString* errorOut) {
    QDir().mkpath(outputDir);
    QString fmt = targetFormat.toLower().trimmed();
    if (fmt.isEmpty()) fmt = "mp3";
    QString br = normalizeBitrate(bitrateKbps);
    if (br.isEmpty()) br = "192k";

    for (int i = 0; i < files.size(); ++i) {
        if (cancel.load()) return false;
        const QString& f = files[i];
        QString outPath = safeBatchOutPath(f, outputDir, QFileInfo(f).completeBaseName() + "." + fmt, "_converted");
        log(QString("[批量音频转换 %1/%2] %3 -> %4").arg(i + 1).arg(files.size()).arg(QFileInfo(f).fileName(), QFileInfo(outPath).fileName()));

        QStringList args = {"-y", "-i", f, "-vn"};
        if (fmt == "mp3") args << "-c:a" << "libmp3lame" << "-b:a" << br;
        else if (fmt == "aac" || fmt == "m4a") args << "-c:a" << "aac" << "-b:a" << br;
        else if (fmt == "flac") args << "-c:a" << "flac";
        else if (fmt == "wav") args << "-c:a" << "pcm_s16le";
        else args << "-b:a" << br;
        args << outPath;
        if (!runFFmpeg(args, {}, log, cancel, errorOut)) return false;
    }
    return true;
}

bool FFmpegEngine::batchStripAudio(const QStringList& files, const QString& outputDir,
                                   const LogCallback& log, const std::atomic<bool>& cancel, QString* errorOut) {
    QDir().mkpath(outputDir);
    for (int i = 0; i < files.size(); ++i) {
        if (cancel.load()) return false;
        const QString& f = files[i];
        QString outPath = safeBatchOutPath(f, outputDir, QFileInfo(f).fileName(), "_noaudio");
        log(QString("[批量去音频 %1/%2] %3 -> %4").arg(i + 1).arg(files.size()).arg(QFileInfo(f).fileName(), QFileInfo(outPath).fileName()));
        if (!runFFmpeg({"-y", "-i", f, "-c:v", "copy", "-an", outPath}, {}, log, cancel, errorOut))
            return false;
    }
    return true;
}

bool FFmpegEngine::batchExtractSubtitles(const QStringList& files, const QString& outputDir,
                                         const QString& targetExt,
                                         const LogCallback& log, const std::atomic<bool>& cancel, QString* errorOut) {
    QDir().mkpath(outputDir);
    QString ext = targetExt.startsWith('.') ? targetExt : ("." + targetExt);
    for (int i = 0; i < files.size(); ++i) {
        if (cancel.load()) return false;
        const QString& f = files[i];
        QString outPath = QDir(outputDir).filePath(QFileInfo(f).completeBaseName() + ext);
        log(QString("[批量抽字幕 %1/%2] %3 -> %4").arg(i + 1).arg(files.size()).arg(QFileInfo(f).fileName(), QFileInfo(outPath).fileName()));
        if (!runFFmpeg({"-y", "-i", f, "-map", "0:s:0", outPath}, {}, log, cancel, errorOut))
            return false;
    }
    return true;
}

bool FFmpegEngine::batchAutoSoftMuxSubtitles(const QStringList& files, const QString& outputDir,
                                             const QString& language,
                                             const LogCallback& log, const std::atomic<bool>& cancel, QString* errorOut) {
    QDir().mkpath(outputDir);
    const QStringList subExts = {"ass", "srt", "ssa", "vtt"};
    int count = 0;
    for (const QString& vid : files) {
        if (cancel.load()) return false;
        QFileInfo fi(vid);
        QString matchedSub;
        for (const QString& se : subExts) {
            QString cand = fi.dir().filePath(fi.completeBaseName() + "." + se);
            if (QFileInfo::exists(cand)) { matchedSub = cand; break; }
        }
        if (matchedSub.isEmpty()) {
            log("[跳过] 未找到同名外挂字幕: " + fi.fileName());
            continue;
        }
        QString outMkv = safeBatchOutPath(vid, outputDir, fi.completeBaseName() + ".mkv", "_sub");
        log(QString("[批量封装字幕] %1 + %2 -> %3").arg(fi.fileName(), QFileInfo(matchedSub).fileName(), QFileInfo(outMkv).fileName()));
        if (!softMuxSubtitle(vid, matchedSub, outMkv, language, log, cancel, errorOut)) return false;
        ++count;
    }
    log(QString("[完成] 共封装 %1 个带字幕 MKV 文件。").arg(count));
    return true;
}

int FFmpegEngine::batchCleanWavVttNames(const QString& rootDir, const LogCallback& log, const std::atomic<bool>& cancel) {
    int renamed = 0;
    QDirIterator it(rootDir, QStringList() << "*.wav.vtt", QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        if (cancel.load()) {
            log("[中止] VTT 清理已取消。");
            return renamed;
        }
        QString oldPath = it.next();
        QFileInfo fi(oldPath);
        QString newName = fi.fileName();
        newName.replace(".wav.vtt", ".vtt", Qt::CaseInsensitive);
        QString newPath = fi.dir().filePath(newName);
        if (QFileInfo::exists(newPath)) {
            log(QString("[跳过] 目标文件已存在，未覆盖: %1").arg(newName));
            continue;
        }
        if (QFile::rename(oldPath, newPath)) {
            log(QString("[重命名] %1 -> %2").arg(fi.fileName(), newName));
            ++renamed;
        } else {
            log(QString("[警告] 重命名失败（可能被占用或无权限）: %1").arg(fi.fileName()));
        }
    }
    log(QString("[完成] VTT 文件名清理完成，共重命名 %1 个文件。").arg(renamed));
    return renamed;
}

bool FFmpegEngine::runFFmpeg(const QStringList& args, const QString& workingDir,
                             const LogCallback& log, const std::atomic<bool>& cancel, QString* errorOut,
                             double expectedDurationSec) {
    QProcess proc;
    if (!workingDir.isEmpty()) proc.setWorkingDirectory(workingDir);
    proc.setProcessChannelMode(QProcess::MergedChannels);

    const QString exe = ffmpegPath();
    QString cmdDisplay = "$ ffmpeg";
    for (const QString& a : args) {
        cmdDisplay += a.contains(' ') ? QString(" \"%1\"").arg(a) : (" " + a);
    }
    log(cmdDisplay);

    proc.start(exe, args);
    if (!proc.waitForStarted(5000)) {
        if (errorOut) *errorOut = "无法启动 ffmpeg: " + exe;
        return false;
    }

    static const QRegularExpression lineSplit(QStringLiteral("[\\r\\n]+"));
    static const QRegularExpression timeRx(QStringLiteral("time=(\\d+):(\\d+):(\\d+\\.\\d+)"));
    auto parseLine = [&](const QString& t) {
        log(t);
        if (expectedDurationSec > 0.1) {
            auto m = timeRx.match(t);
            if (m.hasMatch()) {
                double sec = m.captured(1).toDouble() * 3600.0 +
                             m.captured(2).toDouble() * 60.0 +
                             m.captured(3).toDouble();
                reportProgress(std::clamp(sec / expectedDurationSec, 0.0, 0.99));
            }
        }
    };

    while (proc.state() != QProcess::NotRunning) {
        if (cancel.load()) {
            proc.kill();
            proc.waitForFinished(2000);
            if (errorOut) *errorOut = "任务已被用户中止。";
            return false;
        }
        if (proc.waitForReadyRead(100)) {
            QString chunk = QString::fromUtf8(proc.readAll());
            for (const QString& line : chunk.split(lineSplit, Qt::SkipEmptyParts)) {
                QString t = line.trimmed();
                if (!t.isEmpty()) parseLine(t);
            }
        }
    }

    QString tail = QString::fromUtf8(proc.readAll());
    for (const QString& line : tail.split(lineSplit, Qt::SkipEmptyParts)) {
        QString t = line.trimmed();
        if (!t.isEmpty()) parseLine(t);
    }

    if (proc.exitCode() != 0) {
        if (errorOut) *errorOut = QString("FFmpeg 执行失败，退出码: %1").arg(proc.exitCode());
        return false;
    }
    return true;
}

bool FFmpegEngine::runCapture(const QString& exe, const QStringList& args,
                              QString& stdOut, QString& stdErr, const std::atomic<bool>& cancel) {
    QProcess proc;
    proc.start(exe, args);
    if (!proc.waitForStarted(5000)) {
        stdErr = "无法启动: " + exe;
        return false;
    }

    QByteArray outBuf;
    QByteArray errBuf;
    // Continuously drain stdout and stderr while running to prevent pipe buffer deadlock
    while (proc.state() != QProcess::NotRunning) {
        if (cancel.load()) {
            proc.kill();
            proc.waitForFinished(1000);
            return false;
        }
        proc.waitForReadyRead(50);
        outBuf.append(proc.readAllStandardOutput());
        errBuf.append(proc.readAllStandardError());
    }
    outBuf.append(proc.readAllStandardOutput());
    errBuf.append(proc.readAllStandardError());

    stdOut = QString::fromUtf8(outBuf);
    stdErr = QString::fromUtf8(errBuf);
    return proc.exitCode() == 0;
}

QString FFmpegEngine::audioExtForCodec(const QString& codec) {
    const QString c = codec.toLower();
    if (c == "aac" || c == "alac") return ".m4a";
    if (c == "mp3") return ".mp3";
    if (c == "opus") return ".opus";
    if (c == "vorbis") return ".ogg";
    if (c == "flac") return ".flac";
    if (c == "ac3") return ".ac3";
    if (c == "eac3") return ".eac3";
    if (c == "dts") return ".dts";
    if (c.startsWith("pcm_")) return ".wav";
    return ".mka";
}

QString FFmpegEngine::subExtForCodec(const QString& codec) {
    const QString c = codec.toLower();
    if (c == "ass" || c == "ssa") return ".ass";
    if (c == "webvtt" || c == "vtt") return ".vtt";
    return ".srt";
}
