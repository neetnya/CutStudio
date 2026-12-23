#pragma once

#include <QMutex>
#include <QPointer>
#include <QQuickFramebufferObject>
#include <QString>
#include <atomic>
#include <memory>
#include <thread>

#include "GpuPixelEngine.h"
#include "mpv_api.h"

/// Ref-counted owner of mpv_handle* shared between MpvVideoItem and MpvRenderer.
/// Guarantees mpv_render_context_free() always runs BEFORE mpv_terminate_destroy().
struct MpvSharedHandle {
    mpv_handle* handle = nullptr;
    std::atomic<bool> itemAlive{true};
    ~MpvSharedHandle() {
        if (handle) {
            MpvApi::instance().terminate_destroy(handle);
            handle = nullptr;
        }
    }
};

class MpvVideoItem : public QQuickFramebufferObject {
    Q_OBJECT
    Q_PROPERTY(bool mpvAvailable READ mpvAvailable NOTIFY mpvAvailableChanged)
    Q_PROPERTY(bool paused READ isPaused NOTIFY pausedChanged)
    Q_PROPERTY(double currentTime READ currentTime NOTIFY playbackStateChanged)
    Q_PROPERTY(double duration READ duration NOTIFY playbackStateChanged)
    Q_PROPERTY(double volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(bool muted READ muted WRITE setMuted NOTIFY volumeChanged)
    Q_PROPERTY(bool compareSplitEnabled READ compareSplitEnabled WRITE setCompareSplitEnabled NOTIFY compareSplitChanged)
    Q_PROPERTY(double compareSplitPos READ compareSplitPos WRITE setCompareSplitPos NOTIFY compareSplitChanged)

public:
    explicit MpvVideoItem(QQuickItem* parent = nullptr);
    ~MpvVideoItem() override;

    Renderer* createRenderer() const override;

    bool mpvAvailable() const { return mpvShared_ && mpvShared_->handle != nullptr; }
    bool isPaused() const { return paused_.load(); }
    double currentTime() const { return currentTime_.load(); }
    double duration() const { return duration_.load(); }
    double volume() const { return volume_.load(); }
    bool muted() const { return muted_.load(); }

    bool compareSplitEnabled() const { return compareSplitEnabled_.load(); }
    void setCompareSplitEnabled(bool v);
    double compareSplitPos() const { return compareSplitPos_.load(); }
    void setCompareSplitPos(double v);

    void setGpuPixelParams(const GpuPixelParams& params);
    GpuPixelParams gpuPixelParams() const;
    std::shared_ptr<GpuPixelEngine> gpuPixelEngine() const { return gpuPixel_; }
    std::shared_ptr<MpvSharedHandle> mpvSharedHandle() const { return mpvShared_; }

    Q_INVOKABLE void loadFile(const QString& path);
    Q_INVOKABLE void addSubtitle(const QString& path);
    Q_INVOKABLE void togglePause();
    Q_INVOKABLE void setPaused(bool paused);
    Q_INVOKABLE void seekFast(double seconds);
    Q_INVOKABLE void seekAbsolute(double seconds);
    Q_INVOKABLE void seekRelative(double deltaSeconds);
    Q_INVOKABLE void frameStep();
    Q_INVOKABLE void frameBackStep();
    Q_INVOKABLE void setVolume(double volume);
    Q_INVOKABLE void setMuted(bool muted);
    Q_INVOKABLE void toggleMute();

signals:
    void mpvAvailableChanged();
    void pausedChanged();
    void playbackStateChanged();
    void volumeChanged();
    void compareSplitChanged();
    void logMessage(const QString& msg);
    void onUpdateRequested();

private slots:
    void doUpdate();

private:
    void sendCommand(const QStringList& args);
    void startEventThread();

    std::shared_ptr<MpvSharedHandle> mpvShared_;
    std::atomic<bool> shuttingDown_{false};
    std::thread eventThread_;

    std::atomic<double> currentTime_{0.0};
    std::atomic<double> duration_{0.0};
    std::atomic<bool> paused_{true};
    std::atomic<double> volume_{100.0};
    std::atomic<bool> muted_{false};
    std::atomic<bool> uiNotifyPending_{false};
    std::atomic<int64_t> ignoreTimePosUntilMs_{0};

    mutable QMutex gpuMutex_;
    GpuPixelParams gpuParams_;
    std::shared_ptr<GpuPixelEngine> gpuPixel_;

    std::atomic<bool> compareSplitEnabled_{false};
    std::atomic<double> compareSplitPos_{0.5};
};
