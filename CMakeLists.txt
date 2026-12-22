cmake_minimum_required(VERSION 3.21)
project(CutStudio VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Quick QuickControls2 OpenGL)

qt_standard_project_setup(REQUIRES 6.5)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../gpupixel/include")
    set(_DEFAULT_GPUPIXEL_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../gpupixel")
else()
    set(_DEFAULT_GPUPIXEL_ROOT "${CMAKE_BINARY_DIR}/_deps/gpupixel")
endif()
set(GPUPIXEL_ROOT "${_DEFAULT_GPUPIXEL_ROOT}" CACHE PATH "Path to GPUPixel source root")
set(GPUPIXEL_BUILD_DIR "${GPUPIXEL_ROOT}/build-win" CACHE PATH "Path to GPUPixel build dir")

qt_add_executable(CutStudio WIN32
    assets/app.rc
    src/main.cpp
    src/mpv_api.h
    src/GpuPixelEngine.h
    src/GpuPixelEngine.cpp
    src/MpvVideoItem.h
    src/MpvVideoItem.cpp
    src/SegmentModel.h
    src/SegmentModel.cpp
    src/FFmpegEngine.h
    src/FFmpegEngine.cpp
    src/AppController.h
    src/AppController.cpp
)

qt_add_qml_module(CutStudio
    URI CutStudio
    VERSION 1.0
    QML_FILES
        qml/DarkButton.qml
        qml/DarkSlider.qml
        qml/DarkSwitch.qml
        qml/DarkCheckBox.qml
        qml/DarkRadio.qml
        qml/DarkComboBox.qml
        qml/DarkTextField.qml
        qml/DarkSpinBox.qml
        qml/Main.qml
        qml/TimelineBar.qml
        qml/TransportBar.qml
        qml/RightSegmentPanel.qml
        qml/LeftDrawerPanel.qml
        qml/ExportDialog.qml
        qml/TracksSubDialog.qml
        qml/BatchToolsDialog.qml
        qml/LogDrawer.qml
)

target_include_directories(CutStudio PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${GPUPIXEL_ROOT}/include
)

target_link_libraries(CutStudio PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::OpenGL
    opengl32
    dwmapi
    "${GPUPIXEL_BUILD_DIR}/out/lib/gpupixel.lib"
)

target_compile_definitions(CutStudio PRIVATE
    UNICODE
    _UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)

if(MSVC)
    target_compile_options(CutStudio PRIVATE /utf-8 /EHsc)
endif()
