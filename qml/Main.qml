import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import CutStudio

ApplicationWindow {
    id: root
    visible: false
    minimumWidth: 880
    minimumHeight: 560
    title: app.currentFileName ? ("CutStudio — " + app.currentFileName) : "CutStudio"
    color: "#090B10"

    Component.onCompleted: {
        // Set initial size & center ONCE imperatively so Windows maximize/restore works natively
        width = Math.min(1280, Math.max(880, Math.round(Screen.desktopAvailableWidth * 0.86)))
        height = Math.min(760, Math.max(560, Math.round(Screen.desktopAvailableHeight * 0.86)))
        x = Screen.virtualX + Math.round((Screen.desktopAvailableWidth - width) / 2)
        y = Screen.virtualY + Math.round((Screen.desktopAvailableHeight - height) / 2)
    }

    property bool showLeftDrawer: false
    property int leftDrawerTab: 0 // 0=GPUPixel, 1=Merge, 2=Batch
    property bool showRightDrawer: true
    property bool showSettingsBar: false
    property string lastSubtitlePath: ""
    readonly property bool isFullscreen: visibility === Window.FullScreen
    property int preFullscreenVisibility: Window.Windowed
    property bool fullscreenHudVisible: false
    property string osdText: ""
    readonly property double effectiveDuration: app.duration > 0 ? app.duration : mpvVideo.duration

    function setFullscreen(fs) {
        if (fs) {
            if (visibility !== Window.FullScreen) {
                preFullscreenVisibility = (visibility === Window.Maximized) ? Window.Maximized : Window.Windowed
                showFullScreen()
                revealFullscreenHud()
            }
        } else {
            if (visibility === Window.FullScreen) {
                fullscreenHudVisible = false
                fullscreenHudTimer.stop()
                if (preFullscreenVisibility === Window.Maximized) showMaximized()
                else showNormal()
            }
        }
    }

    function toggleFullscreen() {
        setFullscreen(!isFullscreen)
    }

    function revealFullscreenHud() {
        if (!isFullscreen) return
        fullscreenHudVisible = true
        fullscreenHudTimer.restart()
    }

    function showOsd(msg) {
        if (app.currentVideoPath === "") return
        osdText = msg
        osdTimer.restart()
    }

    Timer {
        id: fullscreenHudTimer
        interval: 2400
        onTriggered: {
            if (!fsHudHover.hovered && !fsProgressSlider.pressed)
                root.fullscreenHudVisible = false
        }
    }

    Timer {
        id: osdTimer
        interval: 700
        onTriggered: root.osdText = ""
    }

    Connections {
        target: app
        function onSubtitleDropped(path) {
            root.lastSubtitlePath = path
        }
    }

    FileDialog {
        id: openVideoDialog
        title: "打开视频文件"
        nameFilters: ["视频文件 (*.mp4 *.mkv *.mov *.avi *.flv *.ts *.webm *.m4v)", "所有文件 (*)"]
        onAccepted: app.openVideo(app.urlToLocalPath(selectedFile))
    }

    readonly property bool shortcutsActive:
        !(activeFocusItem && (activeFocusItem instanceof TextInput || activeFocusItem instanceof TextEdit)) &&
        !exportDialog.opened && !tracksSubDialog.opened && !batchToolsDialog.opened

    // Player & editing keyboard shortcuts (automatically disabled while typing or in modals)
    Shortcut {
        enabled: root.shortcutsActive
        sequence: "Space"
        onActivated: {
            if (app.currentVideoPath === "") return
            mpvVideo.togglePause()
            if (root.isFullscreen) root.showOsd(mpvVideo.paused ? "❚❚ 暂停" : "▶ 播放")
        }
    }
    Shortcut {
        enabled: root.shortcutsActive
        sequence: "Left"
        onActivated: {
            if (app.currentVideoPath === "") return
            mpvVideo.seekRelative(-5.0)
            root.showOsd("« 5s")
        }
    }
    Shortcut {
        enabled: root.shortcutsActive
        sequence: "Right"
        onActivated: {
            if (app.currentVideoPath === "") return
            mpvVideo.seekRelative(5.0)
            root.showOsd("5s »")
        }
    }
    Shortcut {
        enabled: root.shortcutsActive
        sequence: "Shift+Left"
        onActivated: {
            if (app.currentVideoPath === "") return
            mpvVideo.seekRelative(-30.0)
            root.showOsd("« 30s")
        }
    }
    Shortcut {
        enabled: root.shortcutsActive
        sequence: "Shift+Right"
        onActivated: {
            if (app.currentVideoPath === "") return
            mpvVideo.seekRelative(30.0)
            root.showOsd("30s »")
        }
    }
    Shortcut { enabled: root.shortcutsActive; sequence: ","; onActivated: mpvVideo.frameBackStep() }
    Shortcut { enabled: root.shortcutsActive; sequence: "."; onActivated: mpvVideo.frameStep() }
    Shortcut { enabled: root.shortcutsActive; sequences: ["Return", "Enter"]; onActivated: root.toggleFullscreen() }
    Shortcut { enabled: root.isFullscreen && root.shortcutsActive; sequence: "Escape"; onActivated: root.setFullscreen(false) }
    Shortcut { enabled: root.shortcutsActive; sequence: "["; onActivated: app.jumpKeyframe(-1) }
    Shortcut { enabled: root.shortcutsActive; sequence: "]"; onActivated: app.jumpKeyframe(1) }
    Shortcut { enabled: root.shortcutsActive; sequence: "I"; onActivated: app.setCurrentSegmentIn() }
    Shortcut { enabled: root.shortcutsActive; sequence: "O"; onActivated: app.setCurrentSegmentOut() }
    Shortcut { enabled: root.shortcutsActive; sequence: "N"; onActivated: app.addSegmentAtPlayhead() }
    Shortcut { enabled: root.shortcutsActive; sequence: "M"; onActivated: mpvVideo.toggleMute() }
    Shortcut { enabled: root.shortcutsActive; sequence: "Delete"; onActivated: app.deleteSelectedSegment() }

    DropArea {
        anchors.fill: parent
        onDropped: (drop) => {
            if (drop.hasUrls) app.handleDroppedUrls(drop.urls)
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // 1. Sleek Top Header Bar (edge-to-edge hairline style)
        Rectangle {
            visible: !root.isFullscreen
            Layout.fillWidth: true
            height: 44
            color: "#11141D"

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                spacing: 8

                DarkButton {
                    text: "打开视频"
                    variant: "primary"
                    onClicked: openVideoDialog.open()
                }

                // Current file & specs
                RowLayout {
                    spacing: 8
                    Layout.maximumWidth: 460
                    Text {
                        text: app.currentFileName ? app.currentFileName : "未加载视频"
                        color: app.currentFileName ? "#F1F5F9" : "#64748B"
                        font.family: "Microsoft YaHei UI"
                        font.pixelSize: 13
                        font.bold: app.currentFileName !== ""
                        elide: Text.ElideMiddle
                        Layout.maximumWidth: 220
                    }
                    Text {
                        visible: app.mediaSummary !== ""
                        text: app.mediaSummary
                        color: "#7C879C"
                        font.family: "Consolas"
                        font.pixelSize: 11
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                }

                // Subtle encoder pill
                Rectangle {
                    radius: 11
                    color: "#171C28"
                    border.color: app.nvencAvailable ? "#065F46" : (app.mfAvailable ? "#1E3A5F" : "#2D3548")
                    border.width: 1
                    implicitHeight: 24
                    implicitWidth: encRow.implicitWidth + 20
                    Row {
                        id: encRow
                        anchors.centerIn: parent
                        spacing: 6
                        Rectangle {
                            width: 6; height: 6; radius: 3
                            anchors.verticalCenter: parent.verticalCenter
                            color: app.nvencAvailable ? "#10B981" : (app.mfAvailable ? "#3B82F6" : "#94A3B8")
                        }
                        Text {
                            id: encText
                            text: app.encoderStatusText
                            color: "#CBD5E1"
                            font.family: "Microsoft YaHei UI"
                            font.pixelSize: 11
                        }
                    }
                }

                Item { Layout.fillWidth: true }

                // Segmented Tool Toggles
                DarkButton {
                    text: app.gpuEnabled ? "● 美颜/调色" : "美颜/调色"
                    variant: (root.showLeftDrawer && root.leftDrawerTab === 0) ? "active" : "ghost"
                    onClicked: {
                        if (root.showLeftDrawer && root.leftDrawerTab === 0) root.showLeftDrawer = false
                        else { root.leftDrawerTab = 0; root.showLeftDrawer = true }
                    }
                }
                DarkButton {
                    text: "合并视频"
                    variant: (root.showLeftDrawer && root.leftDrawerTab === 1) ? "active" : "ghost"
                    onClicked: {
                        if (root.showLeftDrawer && root.leftDrawerTab === 1) root.showLeftDrawer = false
                        else { root.leftDrawerTab = 1; root.showLeftDrawer = true }
                    }
                }
                DarkButton {
                    text: "批量工具"
                    variant: "ghost"
                    onClicked: batchToolsDialog.open()
                }

                Rectangle { width: 1; height: 18; color: "#232938" }

                DarkButton {
                    text: "音轨 / 字幕"
                    variant: "ghost"
                    onClicked: tracksSubDialog.open()
                }
                DarkButton {
                    text: "分段 (" + app.segments.count + ")"
                    variant: root.showRightDrawer ? "active" : "ghost"
                    onClicked: root.showRightDrawer = !root.showRightDrawer
                }
                DarkButton {
                    text: "⚙"
                    hPad: 9
                    variant: root.showSettingsBar ? "active" : "ghost"
                    onClicked: root.showSettingsBar = !root.showSettingsBar
                }
            }

            // Bottom hairline
            Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: "#1E2330" }
        }

        // Collapsible Settings Strip
        Rectangle {
            visible: !root.isFullscreen && root.showSettingsBar
            Layout.fillWidth: true
            height: 44
            color: "#141824"

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 14; anchors.rightMargin: 14
                spacing: 12

                Text { text: "默认编码器"; color: "#8B95A9"; font.pixelSize: 12 }
                DarkComboBox {
                    model: ["auto", "h264_nvenc", "h264_mf", "libx264"]
                    currentIndex: Math.max(0, model.indexOf(app.selectedEncoder))
                    onActivated: app.selectedEncoder = currentText
                    implicitWidth: 130
                }
                Text { text: "画质 (CQ/CRF)"; color: "#8B95A9"; font.pixelSize: 12 }
                DarkSpinBox {
                    from: 10; to: 35; value: app.quality
                    onValueModified: app.quality = value
                }
                Text { text: "ffmpeg"; color: "#8B95A9"; font.pixelSize: 12 }
                DarkTextField {
                    text: app.ffmpegPath
                    onEditingFinished: app.ffmpegPath = text
                    implicitWidth: 150
                }
                Text { text: "ffprobe"; color: "#8B95A9"; font.pixelSize: 12 }
                DarkTextField {
                    text: app.ffprobePath
                    onEditingFinished: app.ffprobePath = text
                    implicitWidth: 150
                }
                Item { Layout.fillWidth: true }
            }

            Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: "#1E2330" }
        }

        // 2. Main Edge-to-Edge Center Workspace
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            LeftDrawerPanel {
                visible: !root.isFullscreen && root.showLeftDrawer
                activeTab: root.leftDrawerTab
                videoItem: mpvVideo
                Layout.preferredWidth: 310
                Layout.fillHeight: true
            }

            // Pure Black Full-Bleed Video Stage
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: "#000000"
                clip: true

                MpvVideoItem {
                    id: mpvVideo
                    anchors.fill: parent
                    Component.onCompleted: app.attachVideoItem(mpvVideo)
                }

                // Stage interaction: focus reset, double-click fullscreen, fullscreen HUD wake
                MouseArea {
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: (root.isFullscreen && !root.fullscreenHudVisible) ? Qt.BlankCursor : Qt.ArrowCursor
                    onPressed: root.contentItem.forceActiveFocus()
                    onPositionChanged: {
                        if (root.isFullscreen) root.revealFullscreenHud()
                    }
                    onDoubleClicked: {
                        if (app.currentVideoPath !== "" && !(app.gpuEnabled && mpvVideo.compareSplitEnabled))
                            root.toggleFullscreen()
                    }
                }

                // Interactive Split-Compare Drag Area
                MouseArea {
                    anchors.fill: parent
                    enabled: app.gpuEnabled && mpvVideo.compareSplitEnabled
                    cursorShape: Qt.SplitHCursor
                    onPressed: (mouse) => mpvVideo.compareSplitPos = mouse.x / width
                    onPositionChanged: (mouse) => {
                        if (pressed) mpvVideo.compareSplitPos = mouse.x / width
                    }
                }

                // Floating Split-Compare labels
                Rectangle {
                    visible: app.gpuEnabled && mpvVideo.compareSplitEnabled && app.currentVideoPath !== ""
                    anchors.top: parent.top; anchors.left: parent.left; anchors.margins: 14
                    radius: 4; color: "#B0000000"; implicitWidth: 50; implicitHeight: 24
                    Text { anchors.centerIn: parent; text: "原画"; color: "#E2E8F0"; font.pixelSize: 11 }
                }
                Rectangle {
                    visible: app.gpuEnabled && mpvVideo.compareSplitEnabled && app.currentVideoPath !== ""
                    anchors.top: parent.top; anchors.right: parent.right; anchors.margins: 14
                    radius: 4; color: "#CC059669"; implicitWidth: 80; implicitHeight: 24
                    Text { anchors.centerIn: parent; text: "GPUPixel"; color: "white"; font.pixelSize: 11; font.bold: true }
                }

                // Clean Minimal Empty State (LosslessCut style)
                Column {
                    visible: app.currentVideoPath === ""
                    anchors.centerIn: parent
                    spacing: 12

                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: 64; height: 64; radius: 16
                        color: "#111520"
                        border.color: "#22293B"
                        Text {
                            anchors.centerIn: parent
                            text: "▶"
                            color: "#3B82F6"
                            font.pixelSize: 24
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: openVideoDialog.open()
                        }
                    }

                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: "拖入视频文件，或点击打开开始剪辑"
                        color: "#94A3B8"; font.family: "Microsoft YaHei UI"; font.pixelSize: 16; font.bold: true
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: "Space 播放/暂停  ·  ←/→ 快退/快进 5s  ·  Enter 全屏  ·  ,/. 逐帧  ·  [/] 关键帧  ·  I/O 设起终点  ·  N 新增分段"
                        color: "#475569"; font.family: "Microsoft YaHei UI"; font.pixelSize: 12
                    }
                }

                // Subtle Seek / Playback OSD Pill
                Rectangle {
                    visible: root.osdText !== ""
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.top: parent.top
                    anchors.topMargin: 22
                    z: 20
                    radius: 8
                    color: "#C80D111A"
                    border.color: "#334155"
                    border.width: 1
                    implicitWidth: osdLabel.implicitWidth + 28
                    implicitHeight: 34

                    Text {
                        id: osdLabel
                        anchors.centerIn: parent
                        text: root.osdText
                        color: "#F8FAFC"
                        font.family: "Microsoft YaHei UI"
                        font.pixelSize: 14
                        font.bold: true
                    }
                }

                // Fullscreen Floating Auto-Hide Control HUD
                Rectangle {
                    id: fsHud
                    visible: root.isFullscreen
                    opacity: root.fullscreenHudVisible ? 1.0 : 0.0
                    enabled: opacity > 0.01
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    anchors.margins: 20
                    z: 30
                    radius: 10
                    color: "#D811141D"
                    border.color: "#283044"
                    border.width: 1
                    implicitHeight: fsHudCol.implicitHeight + 18

                    Behavior on opacity { NumberAnimation { duration: 160 } }

                    HoverHandler {
                        id: fsHudHover
                        onHoveredChanged: {
                            if (hovered) fullscreenHudTimer.stop()
                            else if (root.isFullscreen) fullscreenHudTimer.restart()
                        }
                    }

                    ColumnLayout {
                        id: fsHudCol
                        anchors.fill: parent
                        anchors.leftMargin: 16
                        anchors.rightMargin: 16
                        anchors.topMargin: 8
                        anchors.bottomMargin: 10
                        spacing: 6

                        DarkSlider {
                            id: fsProgressSlider
                            Layout.fillWidth: true
                            from: 0
                            to: Math.max(0.001, root.effectiveDuration)
                            property double lastScrubMs: 0
                            Binding {
                                target: fsProgressSlider
                                property: "value"
                                value: Math.min(fsProgressSlider.to, Math.max(0, mpvVideo.currentTime))
                                when: !fsProgressSlider.pressed
                                restoreMode: Binding.RestoreNone
                            }
                            onMoved: {
                                var now = Date.now()
                                if (now - lastScrubMs >= 75) {
                                    lastScrubMs = now
                                    mpvVideo.seekFast(value)
                                }
                            }
                            onPressedChanged: {
                                if (!pressed) {
                                    mpvVideo.seekAbsolute(value)
                                    if (root.isFullscreen) fullscreenHudTimer.restart()
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            DarkButton {
                                text: "« 5s"
                                implicitHeight: 30
                                hPad: 10
                                onClicked: {
                                    mpvVideo.seekRelative(-5.0)
                                    root.showOsd("« 5s")
                                }
                            }
                            DarkButton {
                                text: mpvVideo.paused ? "▶ 播放" : "❚❚ 暂停"
                                variant: "primary"
                                implicitHeight: 30
                                hPad: 14
                                onClicked: mpvVideo.togglePause()
                            }
                            DarkButton {
                                text: "5s »"
                                implicitHeight: 30
                                hPad: 10
                                onClicked: {
                                    mpvVideo.seekRelative(5.0)
                                    root.showOsd("5s »")
                                }
                            }

                            Text {
                                text: app.formatTime(mpvVideo.currentTime) + " / " + app.formatTime(root.effectiveDuration)
                                color: "#93C5FD"
                                font.family: "Consolas"
                                font.pixelSize: 12
                                font.bold: true
                                leftPadding: 6
                            }

                            Item { Layout.fillWidth: true }

                            Text {
                                text: "Space 播放/暂停 · ←/→ 快退/快进 5s · Enter / Esc 退出全屏"
                                color: "#7C879C"
                                font.family: "Microsoft YaHei UI"
                                font.pixelSize: 11
                            }

                            DarkButton {
                                text: "退出全屏"
                                implicitHeight: 30
                                hPad: 12
                                onClicked: root.setFullscreen(false)
                            }
                        }
                    }
                }
            }

            RightSegmentPanel {
                visible: !root.isFullscreen && root.showRightDrawer
                videoItem: mpvVideo
                Layout.preferredWidth: 280
                Layout.fillHeight: true
            }
        }

        // 3. Bottom LosslessCut-style Timeline + Centered Transport Deck
        Rectangle {
            visible: !root.isFullscreen
            Layout.fillWidth: true
            implicitHeight: bottomDeck.implicitHeight + 16
            color: "#11141D"

            Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; height: 1; color: "#1E2330" }

            ColumnLayout {
                id: bottomDeck
                anchors.fill: parent
                anchors.leftMargin: 12; anchors.rightMargin: 12
                anchors.topMargin: 8; anchors.bottomMargin: 8
                spacing: 8

                TimelineBar {
                    id: timeline
                    Layout.fillWidth: true
                    duration: root.effectiveDuration
                    currentTime: mpvVideo.currentTime
                    keyframes: app.keyframes
                    onScrubRequested: (sec) => mpvVideo.seekFast(sec)
                    onSeekCommitted: (sec) => mpvVideo.seekAbsolute(sec)
                }

                TransportBar {
                    Layout.fillWidth: true
                    videoItem: mpvVideo
                    timelineZoom: timeline.zoom
                    onZoomChangedBySlider: (z) => timeline.zoom = z
                    onFullscreenClicked: root.toggleFullscreen()
                    onExportClicked: exportDialog.open()
                }
            }
        }

        // 4. Slim Bottom Status & Collapsible Log Drawer
        LogDrawer {
            visible: !root.isFullscreen
            Layout.fillWidth: true
        }
    }

    ExportDialog {
        id: exportDialog
        defaultBurnSubPath: root.lastSubtitlePath
    }

    TracksSubDialog {
        id: tracksSubDialog
        externalSubPath: root.lastSubtitlePath
    }

    BatchToolsDialog {
        id: batchToolsDialog
    }
}
