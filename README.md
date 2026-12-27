# REAPER Editing Effects

## LiveGrade: interactive video and titles

Open [the example project](demo/LiveGrade.rpp) or [watch the REAPER recording](demo/LiveGrade-in-REAPER.mp4). The project uses a silent AI-generated guitar clip in `demo/Media`. Keep that directory beside the project.

1. On a video track, open **FX > Add**, search for **LiveGrade** and choose **CLAP: LiveGrade (Editing Effects)**. If REAPER was already running during installation, rescan CLAP plugins or restart it.
2. Open **View > Video** (`Shift+V`) and start playback. Drag Exposure, Contrast, Saturation, Warmth or Vignette. Their defaults preserve the original image.
3. Use **Text overlay > Edit...** and type a title. Press Enter. The dropdown returns to Title. Edit again and clear the field to remove the title.
4. Adjust text size, horizontal and vertical position, opacity, and background darkness. Use **Param > Show track envelope** on a slider to animate it. For different words at different times, use separate instances with their text opacity envelopes.

LiveGrade processes incoming frames in the track FX chain and passes stereo audio through. It uses its own Vulkan shader and Pango text rendering independently of Bloodshot. The caption is one line of white text per instance, saved in the project. Long lines are shortened to fit. Size is relative to frame height. Position ranges from one edge of the usable area to the other. The background moves with the text. Video requires an input frame and a Vulkan GPU.

The Linux plugin is installed in `~/.clap/LiveGrade.clap`. See [build and test notes](native/README.md).

## Bloodshot action (Linux)

Save the project in a writable folder. Select one normal-speed, constant-frame-rate H.264 MP4 item and press `?` to open the Actions list. Run **Bloodshot: Render editing effect as new take**. Enter `warm`, `cool`, `lift`, `contrast`, `blur` or `grain` and a strength from 1 to 100. REAPER waits for the render, so try a short selection split into its own item first.

The action renders the source trim, rounded to video frames. It does not bake in REAPER FX, fades or take settings. It writes a new MP4 in the project media directory and activates it as a new take. The first audio stream is trimmed and re-encoded to AAC when present. Use `T` to cycle takes or Undo to revert the item. Undo leaves the rendered file on disk.

The action uses `~/Projects/reaper-editing-effects/render_take.py`, `~/Projects/bloodshot/target/bloodshot`, WGPU under `target/wgpu-29`, Vulkan and system FFmpeg 9.1. Keep both project folders in place. To register manually use Actions > Show action list > New action > Load ReaScript and choose `Bloodshot.lua`. The render tests require these dependencies.

## Native Video Processor chains

1. Put a video item on a track. Open the track's **FX** window.
2. Choose **FX > Add FX chain** and browse to this project's `FXChains` folder. Load one `.RfxChain` file.
3. Open **View > Video** and play the clip. Select the Video Processor in the FX window to adjust its knobs. **Mix** at zero shows the original colors. Use the **Param** menu to automate Mix.

Each chain contains the entire effect. No external plug-ins or scripts are needed. To edit an effect directly, add **Video processor**, replace its editor contents with the matching `effects/*.eel` text and press Ctrl+S to compile.

| Effect | Starting look | Adjustment |
| --- | --- | --- |
| Amber Fade | Warm film with lifted blacks | Turn Warmth negative for a cooler wash. |
| Silver Print | High-contrast monochrome | Reduce Contrast to recover shadow detail. |
| Neon Ink | Indigo and coral duotone | Narrow Transition width for a stencil. |
| Red Spotlight | Reds against grayscale | Raise Red dominance to exclude skin tones. |
| Arcade Poster | Four levels per RGB channel | Try two levels for an eight-color palette. |
| Teal Shadows | Cool shadows and golden highlights | Adjust the two tints independently. |

These are full-frame RGB effects. Stacking them adds one pixel pass per effect. Try Silver Print before Neon Ink to control the contrast going into the duotone.

## Development

Run `python3 build.py` to regenerate the chains, then `python3 -m unittest -v` with NumPy installed. The tests evaluate the pixel expressions on a 4,096-color grid and check the packaged files. They do not emulate REAPER's video input, compiler or FX loader.
