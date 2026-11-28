# Bak-Tsiu

Bak-Tsiu is a native Windows image and video comparison viewer. Drop files onto the window, choose two entries in the inspector, and compare them with a wipe, synchronized columns, or a perceptual difference heatmap. At high zoom, individual pixels display their linear ACES AP1 values.

[Controls and comparison workflows](docs/quickstart_guide.md)

## Run

Open `baktsiu.exe` from the portable directory. Keep its codec DLLs beside it. A system OpenGL 3.3 driver is required. RGB histograms use OpenGL 4.3 when available.

```powershell
.\baktsiu.exe --split reference.png candidate.webp
.\baktsiu.exe --columns original.mp4 export.mkv
.\baktsiu.exe comparison.bts
```

## Build on Windows

Use Visual Studio 2022 with the Desktop development with C++ workload, a Windows SDK, and CMake 3.22 or newer. Run these commands from the repository root.

```powershell
git submodule update --init --recursive
cmake -S . -B build/remake -G "Visual Studio 17 2022" -A x64
cmake --build build/remake --config Release --target baktsiu --parallel
cmake --install build/remake --config Release --component Viewer --prefix build/remake/portable
```

The build includes common raster formats, animated GIF, Radiance HDR, ICO, OpenEXR, SVG, and DDS. Windows Imaging Component also supplies installed system image codecs. CMake downloads a hash-pinned LunaSVG source archive if a local SDK is unavailable.

For video, place the 64-bit libmpv SDK in `third_party/mpv`. For JPEG XL, AVIF, WebP and TIFF, provide their development files under `third_party` or pass `-DCODEC_ROOT="C:/path/to/vcpkg/installed/x64-windows"` at configure time. CMake reports which SDKs it found. The portable install copies the detected codec DLLs. Libmpv loads on first video use.

The Directory Opus button script accepts selections from multiple visible tabs. Set `BAKTSIU_EXE` near the top of the script if you move the portable folder.

## Verify

```powershell
cmake -S . -B build/remake -DBAKTSIU_TESTS=ON
cmake --build build/remake --config Release --target viewer_tests --parallel
ctest --test-dir build/remake -C Release --output-on-failure
```

The tests use a hidden graphics context. They cover legacy sessions, media ordering, GPU color output, histogram edge pixels, Unicode image loading, rendered viewer frames, and exact video seeking when libmpv is enabled.

## Code

The C++20 viewer keeps paths and selection history in `library`, decodes still images on a background worker in `media_loader`, and drives libmpv asynchronously in `video_source`. Both media types use `comparison` for grading, inspection, and presentation. Only the selected sources need decoded pixel data. The window waits for input or a decoder notification when the view is idle.
