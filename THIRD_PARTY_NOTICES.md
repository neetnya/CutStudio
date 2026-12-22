# Third-Party Open Source Notices

This project links against or invokes the following third-party open-source components. Their respective copyrights and licenses apply to each component.

---

## Qt 6
- **Project**: https://www.qt.io/
- **License**: GNU Lesser General Public License v3.0 (LGPL-3.0-only)
- **Usage**: Dynamically linked UI, OpenGL, and QML runtime libraries (`Qt6*.dll`).

## GPUPixel
- **Project**: https://github.com/pixpark/gpupixel
- **Copyright**: Copyright © PixPark
- **License**: Apache License 2.0
- **Usage**: Dynamically linked GPU image/video filter library (`gpupixel.dll`) and LUT resources (`res/lookup_*.png`).

## libmpv (mpv)
- **Project**: https://mpv.io/
- **License**: GNU General Public License v2.0 or later (GPL-2.0-or-later) / GNU Lesser General Public License v2.1 or later (LGPL-2.1-or-later), depending on build configuration
- **Usage**: Dynamically loaded at runtime (`libmpv-2.dll`) for hardware-accelerated video decoding and OpenGL preview rendering.

## FFmpeg
- **Project**: https://ffmpeg.org/
- **License**: GNU General Public License v2.0/v3.0 or GNU Lesser General Public License v2.1+ (depending on build configuration)
- **Usage**: Invoked as external CLI executables (`ffmpeg` / `ffprobe`) for media probing, cutting, merging, muxing/demuxing, subtitle processing, and batch transcoding.
