#include <QDir>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <dwmapi.h>
#include <windows.h>

#include "AppController.h"
#include "MpvVideoItem.h"

// Request high-performance discrete GPU on NVIDIA Optimus / AMD Switchable Graphics laptops
// (increases 1080p GPUPixel throughput from ~115 fps on iGPU to ~300 fps on dGPU)
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement = 0x00000001;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}

int main(int argc, char* argv[]) {
    // Must use OpenGL backend so libmpv's OpenGL render_context renders directly into Qt Quick FBOs
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
    QQuickStyle::setStyle("Basic");

    QGuiApplication app(argc, argv);
    app.setOrganizationName("CutStudio");
    app.setApplicationName("CutStudio");
    const QString icoPath = QDir(QCoreApplication::applicationDirPath()).filePath("app.ico");
    if (QFile::exists(icoPath)) app.setWindowIcon(QIcon(icoPath));

    qmlRegisterType<MpvVideoItem>("CutStudio", 1, 0, "MpvVideoItem");

    AppController controller;

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("app", &controller);

    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
        []() { QCoreApplication::exit(-1); }, Qt::QueuedConnection);

    engine.loadFromModule("CutStudio", "Main");

    // Apply Windows 10/11 native dark title bar BEFORE showing window to eliminate any flash/color shift
    if (!engine.rootObjects().isEmpty()) {
        if (auto* win = qobject_cast<QQuickWindow*>(engine.rootObjects().first())) {
            win->create();
            HWND hwnd = reinterpret_cast<HWND>(win->winId());
            BOOL dark = TRUE;
            DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark));
            win->show();
        }
    }

    return app.exec();
}
