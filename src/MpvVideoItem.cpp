#include "MpvVideoItem.h"

#include <QCoreApplication>
#include <QDir>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFunctions>
#include <QQuickOpenGLUtils>
#include <QQuickWindow>
#include <algorithm>
#include <chrono>
#include <cstring>
#include <vector>

namespace {

constexpr uint64_t kPropTimePos = 1;
constexpr uint64_t kPropDuration = 2;
constexpr uint64_t kPropPause = 3;
constexpr uint64_t kMpvRenderUpdateFrame = 1;

void* getProcAddressMpv(void* ctx, const char* name) {
    auto* glctx = static_cast<QOpenGLContext*>(ctx);
    if (!glctx) glctx = QOpenGLContext::currentContext();
    if (!glctx) return nullptr;
    return reinterpret_cast<void*>(glctx->getProcAddress(QByteArray(name)));
}

struct RenderCallbackCtx {
    QPointer<MpvVideoItem> item;
    std::shared_ptr<MpvSharedHandle> shared;
};

void onMpvRenderUpdate(void* ctx) {
    auto* cb = static_cast<RenderCallbackCtx*>(ctx);
    if (!cb || !cb->shared || !cb->shared->itemAlive.load()) return;
    QPointer<MpvVideoItem> item = cb->item;
    if (item) {
        QMetaObject::invokeMethod(item.data(), "onUpdateRequested", Qt::QueuedConnection);
    }
}

class MpvRenderer : public QQuickFramebufferObject::Renderer {
public:
    explicit MpvRenderer(MpvVideoItem* item)
        : mpvShared_(item->mpvSharedHandle()), gpuPixel_(item->gpuPixelEngine()) {
        cbCtx_.item = item;
        cbCtx_.shared = mpvShared_;
    }

    ~MpvRenderer() override {
        if (renderCtx_) {
            MpvApi::instance().render_context_set_update_callback(renderCtx_, nullptr, nullptr);
            MpvApi::instance().render_context_free(renderCtx_);
            renderCtx_ = nullptr;
        }
        // mpvShared_ is released AFTER renderCtx_ is freed, guaranteeing safe destruction order!
    }

    QOpenGLFramebufferObject* createFramebufferObject(const QSize& size) override {
        if (!renderCtx_ && mpvShared_ && mpvShared_->handle) {
            mpv_opengl_init_params glInit{getProcAddressMpv, QOpenGLContext::currentContext()};
            mpv_render_param params[] = {
                {MPV_RENDER_PARAM_API_TYPE, const_cast<char*>(MPV_RENDER_API_TYPE_OPENGL)},
                {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &glInit},
                {MPV_RENDER_PARAM_INVALID, nullptr}
            };
            if (MpvApi::instance().render_context_create(&renderCtx_, mpvShared_->handle, params) >= 0) {
                MpvApi::instance().render_context_set_update_callback(renderCtx_, onMpvRenderUpdate, &cbCtx_);
            }
        }
        forceRedraw_ = true;
        return QQuickFramebufferObject::Renderer::createFramebufferObject(size);
    }

    void synchronize(QQuickFramebufferObject* fboItem) override {
        auto* v = static_cast<MpvVideoItem*>(fboItem);
        GpuPixelParams newParams = v->gpuPixelParams();
        bool newSplitEn = v->compareSplitEnabled();
        double newSplitPos = v->compareSplitPos();

        if (newParams != cachedParams_ ||
            newSplitEn != splitEnabled_ ||
            std::abs(newSplitPos - splitPos_) > 0.001) {
            cachedParams_ = newParams;
            splitEnabled_ = newSplitEn;
            splitPos_ = newSplitPos;
            forceRedraw_ = true;
        }
    }

    void render() override {
        auto* fbo = framebufferObject();
        if (!fbo) return;

        auto* gl = QOpenGLContext::currentContext()->functions();
        const int w = fbo->width();
        const int h = fbo->height();

        if (!renderCtx_) {
            gl->glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
            gl->glClear(GL_COLOR_BUFFER_BIT);
            return;
        }

        auto& api = MpvApi::instance();
        const uint64_t flags = api.render_context_update(renderCtx_);
        const bool hasNewFrame = (flags & kMpvRenderUpdateFrame) != 0;

        if (!hasNewFrame && !forceRedraw_) {
            return;
        }
        forceRedraw_ = false;

        mpv_opengl_fbo mpfbo{static_cast<int>(fbo->handle()), w, h, 0};
        int flipY = 0;
        int blockForTarget = 0;
        mpv_render_param params[] = {
            {MPV_RENDER_PARAM_OPENGL_FBO, &mpfbo},
            {MPV_RENDER_PARAM_FLIP_Y, &flipY},
            {MPV_RENDER_PARAM_BLOCK_FOR_TARGET_TIME, &blockForTarget},
            {MPV_RENDER_PARAM_INVALID, nullptr}
        };
        api.render_context_render(renderCtx_, params);

        if (hasNewFrame && api.render_context_report_swap) {
            api.render_context_report_swap(renderCtx_);
        }

        if (cachedParams_.hasActiveEffect() && gpuPixel_ && w > 0 && h > 0) {
            const size_t bytes = static_cast<size_t>(w) * static_cast<size_t>(h) * 4;
            rawBuf_.resize(bytes);
            gl->glBindFramebuffer(GL_FRAMEBUFFER, fbo->handle());
            gl->glPixelStorei(GL_PACK_ALIGNMENT, 1);
            gl->glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rawBuf_.data());

            if (gpuPixel_->processRgbaFrame(rawBuf_.data(), w, h, cachedParams_, filteredBuf_) &&
                filteredBuf_.size() == bytes) {
                if (splitEnabled_) {
                    int splitX = std::clamp(static_cast<int>(w * splitPos_), 0, w);
                    for (int y = 0; y < h; ++y) {
                        uint8_t* dstRow = filteredBuf_.data() + static_cast<size_t>(y) * w * 4;
                        const uint8_t* srcRow = rawBuf_.data() + static_cast<size_t>(y) * w * 4;
                        if (splitX > 0) {
                            std::memcpy(dstRow, srcRow, static_cast<size_t>(splitX) * 4);
                        }
                        for (int dx = -1; dx <= 1; ++dx) {
                            int lx = splitX + dx;
                            if (lx >= 0 && lx < w) {
                                dstRow[lx * 4 + 0] = 59;
                                dstRow[lx * 4 + 1] = 130;
                                dstRow[lx * 4 + 2] = 246;
                                dstRow[lx * 4 + 3] = 255;
                            }
                        }
                    }
                }

                gl->glBindTexture(GL_TEXTURE_2D, fbo->texture());
                gl->glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
                gl->glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, filteredBuf_.data());
                gl->glBindTexture(GL_TEXTURE_2D, 0);
            }
        }

        QQuickOpenGLUtils::resetOpenGLState();
    }

private:
    std::shared_ptr<MpvSharedHandle> mpvShared_;
    RenderCallbackCtx cbCtx_;
    mpv_render_context* renderCtx_ = nullptr;
    std::shared_ptr<GpuPixelEngine> gpuPixel_;
    GpuPixelParams cachedParams_;
    bool splitEnabled_ = false;
    double splitPos_ = 0.5;
    bool forceRedraw_ = true;
    std::vector<uint8_t> rawBuf_;
    std::vector<uint8_t> filteredBuf_;
};

} // namespace

MpvVideoItem::MpvVideoItem(QQuickItem* parent)
    : QQuickFramebufferObject(parent), gpuPixel_(std::make_shared<GpuPixelEngine>()) {
    setMirrorVertically(false);
    connect(this, &MpvVideoItem::onUpdateRequested, this, &MpvVideoItem::doUpdate, Qt::QueuedConnection);

    auto& api = MpvApi::instance();
    const QString appDir = QCoreApplication::applicationDirPath();
    bool loaded = api.load(reinterpret_cast<const wchar_t*>(appDir.utf16()));
    if (!loaded) {
        const QString envDir = qEnvironmentVariable("CUTSTUDIO_MPV_DIR");
        if (!envDir.isEmpty()) {
            loaded = api.load(reinterpret_cast<const wchar_t*>(envDir.utf16()));
        }
    }

    if (loaded) {
        mpv_handle* h = api.create();
        if (h) {
            api.set_option_string(h, "config", "no");
            api.set_option_string(h, "vo", "libmpv");
            api.set_option_string(h, "hwdec", "auto");
            api.set_option_string(h, "hwdec-codecs", "all");
            api.set_option_string(h, "vd-lavc-threads", "0");
            api.set_option_string(h, "vd-lavc-dr", "yes");
            api.set_option_string(h, "opengl-pbo", "yes");
            api.set_option_string(h, "video-sync", "audio");
            api.set_option_string(h, "keep-open", "yes");
            api.set_option_string(h, "hr-seek", "yes");
            api.set_option_string(h, "idle", "yes");
            api.request_log_messages(h, "warn");

            if (api.initialize(h) < 0) {
                api.terminate_destroy(h);
            } else {
                mpvShared_ = std::make_shared<MpvSharedHandle>();
                mpvShared_->handle = h;
                api.observe_property(h, kPropTimePos, "time-pos", MPV_FORMAT_DOUBLE);
                api.observe_property(h, kPropDuration, "duration", MPV_FORMAT_DOUBLE);
                api.observe_property(h, kPropPause, "pause", MPV_FORMAT_FLAG);
                startEventThread();
            }
        }
    }
}

MpvVideoItem::~MpvVideoItem() {
    shuttingDown_.store(true);
    if (mpvShared_) {
        mpvShared_->itemAlive.store(false);
        if (mpvShared_->handle) {
            const char* cmd[] = {"quit", nullptr};
            MpvApi::instance().command_async(mpvShared_->handle, 0, cmd);
        }
    }
    if (eventThread_.joinable()) eventThread_.join();
    // Releasing mpvShared_ here only calls mpv_terminate_destroy once MpvRenderer is also destroyed
    mpvShared_.reset();
}

QQuickFramebufferObject::Renderer* MpvVideoItem::createRenderer() const {
    return new MpvRenderer(const_cast<MpvVideoItem*>(this));
}

void MpvVideoItem::doUpdate() {
    update();
}

void MpvVideoItem::startEventThread() {
    auto shared = mpvShared_;
    eventThread_ = std::thread([this, shared]() {
        auto& api = MpvApi::instance();
        auto lastUiEmit = std::chrono::steady_clock::now();

        while (!shuttingDown_.load() && shared && shared->handle) {
            mpv_event* ev = api.wait_event(shared->handle, 0.2);
            if (!ev || ev->event_id == MPV_EVENT_NONE) continue;
            if (ev->event_id == MPV_EVENT_SHUTDOWN) break;
            if (shuttingDown_.load() || !shared->itemAlive.load()) break;

            if (ev->event_id == MPV_EVENT_PROPERTY_CHANGE && ev->data) {
                auto* prop = static_cast<mpv_event_property*>(ev->data);
                if (ev->reply_userdata == kPropTimePos && prop->format == MPV_FORMAT_DOUBLE && prop->data) {
                    auto now = std::chrono::steady_clock::now();
                    int64_t nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
                    if (nowMs < ignoreTimePosUntilMs_.load()) {
                        continue;
                    }
                    currentTime_.store(*static_cast<double*>(prop->data));
                    if (std::chrono::duration_cast<std::chrono::milliseconds>(now - lastUiEmit).count() >= 33) {
                        lastUiEmit = now;
                        if (!uiNotifyPending_.exchange(true)) {
                            QMetaObject::invokeMethod(this, [this]() {
                                uiNotifyPending_.store(false);
                                emit playbackStateChanged();
                            }, Qt::QueuedConnection);
                        }
                    }
                } else if (ev->reply_userdata == kPropDuration && prop->format == MPV_FORMAT_DOUBLE && prop->data) {
                    duration_.store(*static_cast<double*>(prop->data));
                    QMetaObject::invokeMethod(this, [this]() { emit playbackStateChanged(); }, Qt::QueuedConnection);
                } else if (ev->reply_userdata == kPropPause && prop->format == MPV_FORMAT_FLAG && prop->data) {
                    bool p = (*static_cast<int*>(prop->data)) != 0;
                    paused_.store(p);
                    QMetaObject::invokeMethod(this, [this]() { emit pausedChanged(); }, Qt::QueuedConnection);
                }
            } else if (ev->event_id == MPV_EVENT_LOG_MESSAGE && ev->data) {
                auto* lm = static_cast<mpv_event_log_message*>(ev->data);
                QString text = QString::fromUtf8(lm->text ? lm->text : "").trimmed();
                if (!text.isEmpty()) {
                    QString line = QString("[mpv/%1] %2").arg(QString::fromUtf8(lm->prefix ? lm->prefix : "mpv"), text);
                    QMetaObject::invokeMethod(this, [this, line]() { emit logMessage(line); }, Qt::QueuedConnection);
                }
            } else if (ev->event_id == MPV_EVENT_FILE_LOADED) {
                QMetaObject::invokeMethod(this, [this]() {
                    emit playbackStateChanged();
                    emit pausedChanged();
                    update();
                }, Qt::QueuedConnection);
            }
        }
    });
}

void MpvVideoItem::sendCommand(const QStringList& args) {
    if (!mpvShared_ || !mpvShared_->handle) return;
    std::vector<QByteArray> utf8;
    utf8.reserve(args.size());
    std::vector<const char*> ptrs;
    ptrs.reserve(args.size() + 1);
    for (const auto& a : args) {
        utf8.push_back(a.toUtf8());
        ptrs.push_back(utf8.back().constData());
    }
    ptrs.push_back(nullptr);
    MpvApi::instance().command_async(mpvShared_->handle, 0, ptrs.data());
}

void MpvVideoItem::setCompareSplitEnabled(bool v) {
    if (compareSplitEnabled_.exchange(v) != v) {
        emit compareSplitChanged();
        update();
    }
}

void MpvVideoItem::setCompareSplitPos(double v) {
    v = std::clamp(v, 0.05, 0.95);
    if (std::abs(compareSplitPos_.load() - v) > 0.001) {
        compareSplitPos_.store(v);
        emit compareSplitChanged();
        update();
    }
}

void MpvVideoItem::setGpuPixelParams(const GpuPixelParams& params) {
    {
        QMutexLocker locker(&gpuMutex_);
        gpuParams_ = params;
    }
    update();
}

GpuPixelParams MpvVideoItem::gpuPixelParams() const {
    QMutexLocker locker(&gpuMutex_);
    return gpuParams_;
}

void MpvVideoItem::loadFile(const QString& path) {
    sendCommand({"loadfile", path, "replace"});
    setPaused(false);
}

void MpvVideoItem::addSubtitle(const QString& path) {
    sendCommand({"sub-add", path, "select"});
    update();
}

void MpvVideoItem::setPaused(bool paused) {
    if (!mpvShared_ || !mpvShared_->handle) return;
    int flag = paused ? 1 : 0;
    paused_.store(paused);
    MpvApi::instance().set_property_async(mpvShared_->handle, 0, "pause", MPV_FORMAT_FLAG, &flag);
    emit pausedChanged();
}

void MpvVideoItem::togglePause() {
    setPaused(!paused_.load());
}

void MpvVideoItem::seekFast(double seconds) {
    double s = std::max(0.0, seconds);
    auto nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                     std::chrono::steady_clock::now().time_since_epoch()).count();
    ignoreTimePosUntilMs_.store(nowMs + 180);
    currentTime_.store(s);
    emit playbackStateChanged();
    sendCommand({"seek", QString::number(s, 'f', 3), "absolute", "keyframes"});
}

void MpvVideoItem::seekAbsolute(double seconds) {
    double s = std::max(0.0, seconds);
    auto nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                     std::chrono::steady_clock::now().time_since_epoch()).count();
    ignoreTimePosUntilMs_.store(nowMs + 220);
    currentTime_.store(s);
    emit playbackStateChanged();
    sendCommand({"seek", QString::number(s, 'f', 3), "absolute", "exact"});
}

void MpvVideoItem::seekRelative(double deltaSeconds) {
    sendCommand({"seek", QString::number(deltaSeconds, 'f', 3), "relative", "exact"});
}

void MpvVideoItem::frameStep() {
    sendCommand({"frame-step"});
}

void MpvVideoItem::frameBackStep() {
    sendCommand({"frame-back-step"});
}

void MpvVideoItem::setVolume(double volume) {
    if (!mpvShared_ || !mpvShared_->handle) return;
    double v = std::clamp(volume, 0.0, 100.0);
    MpvApi::instance().set_property_async(mpvShared_->handle, 0, "volume", MPV_FORMAT_DOUBLE, &v);
}
