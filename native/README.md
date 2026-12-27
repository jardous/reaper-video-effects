# LiveGrade build notes

Linux x86-64, GNU C++20, CMake, Ninja, glslc, pkg-config, Vulkan loader, Pango/Cairo and GoogleTest are required. The CLAP adapter uses REAPER's `cockos.reaper_extension`, `clap_get_reaper_context` and `video_CreateVideoProcessor`. Tested with REAPER 7.85 on Linux. Other hosts cannot provide this extension.

The working tree includes local SDK checkouts. For a fresh source copy, populate `vendor` in this directory with these revisions:

| Path | Repository | Commit |
|---|---|---|
| `vendor/clap` | https://github.com/free-audio/clap | `e0657772aac32bb40ab383d9bc2e342ee77aab6a` |
| `vendor/reaper-sdk` | https://github.com/justinfrankel/reaper-sdk | `61cc0d4ada1e4d8438186ed8ba5e5f9d72b148b9` |
| `vendor/vulkan` | https://github.com/KhronosGroup/Vulkan-Headers | `2cd90f9d20df57eac214c148f3aed885372ddcfe` |

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j2
ctest --test-dir build -V
```

With REAPER closed, install the resulting `build/LiveGrade.clap` under `~/.clap/`. The compiled shader is embedded. The video thread submits one compute dispatch per frame, synchronously reads back packed pixels, and reuses allocations and shaped glyphs. The audio thread only copies audio and accepts parameter changes. No local video files are created during playback.

The timing test processes 60 frames at each resolution after warmup. It includes CPU staging, title positioning, GPU dispatch and readback. Video decoding, host format conversion, screen presentation and file encoding are outside the measurement.
