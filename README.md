# REAPER Video Effects

## Video demos

Select an animated preview to open the full MP4.

[![Animated overlays layered over guitar footage in REAPER](demo/overlays.webp)](demo/LiveGrade-Overlays.mp4)

**[LiveGrade 1.3: eight animated overlays in 20 seconds](demo/LiveGrade-Overlays.mp4)** · [Open the automated project](demo/Overlays.rpp)

[![Creative effects running live in REAPER](demo/creative.webp)](demo/LiveGrade-Creative.mp4)

**[LiveGrade 1.2: eight creative effects in 20 seconds](demo/LiveGrade-Creative.mp4)** · [Open the automated project](demo/Creative.rpp)

| LiveGrade: transitions and titles · 0:20 | LiveGrade: live controls · 0:17 |
| --- | --- |
| [![Mosaic transition between two guitar clips with a gold Retro 3D title](demo/transitions.webp)](demo/LiveGrade-Transitions.mp4) | [![Moving the AFTER HOURS title during playback in REAPER](demo/livegrade.webp)](demo/LiveGrade-in-REAPER.mp4) |
| [Watch four transitions](demo/LiveGrade-Transitions.mp4) with different title styles. | [Adjust color and edit text](demo/LiveGrade-in-REAPER.mp4) while the video plays. |
| **Bloodshot: REAPER walkthrough · 0:36** | **Bloodshot: before and after · 0:22** |
| [![Running the Bloodshot action and entering an effect in REAPER](demo/walkthrough.webp)](demo/REAPER-Bloodshot-Walkthrough.mp4) | [![Moving divider comparing the original guitar footage with the Cool effect](demo/bloodshot.webp)](demo/REAPER-Bloodshot.mp4) |
| [Follow the walkthrough](demo/REAPER-Bloodshot-Walkthrough.mp4) to render a new take, compare it and undo. | [Compare six effects](demo/REAPER-Bloodshot.mp4) against the original footage. |

Try the effects on the AI-generated source clips: [striped guitar](demo/Media/Shark.mp4), [purple V](demo/Media/Violet.mp4) and [red guitar](demo/guitar.mp4).

## Video effects prompt

Press `?` in REAPER and run **Video effects: Prompt LiveGrade or Bloodshot**. On a new installation use **Actions > Show action list > New action > Load ReaScript** and select [VideoPrompt.lua](VideoPrompt.lua). Keep both Lua scripts and both Python workers together. The prompt shows the engine and settings for confirmation before applying them.

| Enter | Result |
|---|---|
| `vhs 40 + embers 70 + warm 30` | Apply three live settings to one selected track. |
| `less embers` | Reduce the active ember mix by 15 percentage points. |
| `overlay speed 25 + effect scale 65` | Adjust the current effects without replacing them. |
| `80s rock concert` or `neon concert` | Apply a named live combination. |
| `warm 35 + contrast 20 + grain 25` or `vintage film` | Render one selected video item as a new Bloodshot take. |
| `render: cool 40 + contrast 30` | Force rendering for settings also available live. |

Offline input accepts effect names from the tables below, plus `warm`, `cool`, `lift`, `contrast`, `saturation`, `vignette`, `effect mix`, `effect scale`, `motion speed`, `overlay mix`, `overlay scale` and `overlay speed`. Separate settings with `+`, `and` or commas. Strength defaults to 60%. Use `subtle` (25%), `strong` (85%), `more` or `less` instead of a number. Live settings accept 0 to 100. Unspecified controls keep their current values.

Live mode uses the first LiveGrade 1.3 instance on the selected track or inserts one. It leaves existing envelopes alone and rejects edits to controls with envelopes. Undo reverses an application. `live:` restricts a request to live controls. `blur` and `grain` automatically select Bloodshot, which accepts only the six effects listed under **Bloodshot action** at 1 to 100%. Rendering processes the source take before track FX. For example, render grain first and apply VHS live in a second request.

Optional natural language: `ollama:MODEL give this a warm concert look with subtle sparks` requires a running local Ollama server and an installed model named `MODEL`. Only the request text and command instructions go to `127.0.0.1:11434`, with no footage. The result passes through the same command validator. REAPER waits for the response. Plain commands work without a model or network.

## LiveGrade: interactive video and titles

Open [the example project](demo/LiveGrade.rpp) or [watch the REAPER recording](demo/LiveGrade-in-REAPER.mp4). The project uses a silent AI-generated guitar clip in `demo/Media`. Keep that directory beside the project.

1. On a video track, open **FX > Add**, search for **LiveGrade** and choose **CLAP: LiveGrade (Video Effects)**. If REAPER was already running during installation, rescan CLAP plugins or restart it.
2. Open **View > Video** (`Shift+V`) and start playback. Drag Exposure, Contrast, Saturation, Warmth or Vignette. Their defaults preserve the original image.
3. Use **Text overlay > Edit...** and type a title. Press Enter. The dropdown returns to Title. Edit again and clear the field to remove the title.
4. Adjust text size, horizontal and vertical position, opacity, and background darkness. Use **Param > Show track envelope** on a slider to animate it. For different words at different times, use separate instances with their text opacity envelopes.

LiveGrade processes incoming frames in the track FX chain and passes stereo audio through. It uses its own Vulkan shader and Pango text rendering independently of Bloodshot. Video requires an input frame and a Vulkan GPU.

The Linux plugin is installed in `~/.clap/LiveGrade.clap`. See [build and test notes](native/README.md).

### Creative effects

Choose **Creative effect** at the bottom of LiveGrade. **Effect mix** blends the look with the incoming video. **Effect scale** changes the look's geometry or sensitivity. **Motion speed** runs from frozen at 0% to double speed at 100%, with normal speed at 50%. Motion follows project time. Halftone and Thermal are static treatments.

| Effect | What to try |
|---|---|
| Prism Split | Separate red and blue around high-contrast shapes. Raise scale for wider fringes. |
| Kaleidoscope | Fold the frame into rotating mirror segments. Scale changes the segment count. |
| Liquid Glass | Send concentric ripples through the shot. Lower mix for subtle refraction. |
| VHS | Add scanlines, drifting tracking noise, and color bleed. |
| Neon Edges | Trace contours in moving cyan and magenta. Scale changes line thickness. |
| Halftone | Print the picture in warm dots on dark blue. Raise scale for coarser dots. |
| Thermal | Map brightness to indigo, red, yellow, and white. Scale shifts the heat range. |
| Starburst | Turn bright highlights into rotating six-point stars. Raise scale for longer rays. |

Each instance combines one creative effect and one animated overlay. LiveGrade processes the transition first, then the creative effect, color controls, overlay and title. **Effect mix** at zero leaves the grade, overlay and title active.

[Creative.rpp](demo/Creative.rpp) switches looks every 2.5 seconds using a stepped envelope. Press Home and Space to play it. To adjust the settings freely on your own clip, start with a fresh instance. Older 1.0 and 1.1 projects open with creative effects off.

### Animated overlays

Select **Overlay** near the bottom of LiveGrade. Try **Embers** over VHS, **Rain** over Neon Edges, or **Hyperspace** over Kaleidoscope. Leave **Creative effect** off to use the overlay alone. Titles stay clear above the light effects.

| Overlay | What it adds |
|---|---|
| Embers | Flickering orange sparks rising through the shot |
| Snow | Soft flakes drifting at three depths |
| Rain | Slanted blue streaks |
| Bokeh | Out-of-focus amber and blue lights |
| Aurora | A flowing green and violet curtain |
| Laser Fan | Sweeping pink and cyan beams |
| Film Burn | A warm light leak rolling in from the left |
| Hyperspace | Radial star trails accelerating toward the edges |

Automate **Overlay mix** to fade the lights in and out. **Overlay scale** changes particle size, beam spacing or pattern detail. **Overlay speed** sets motion independently of the creative effect: 0% holds the initial pattern, 50% is normal and 100% is double speed. Motion follows project time, so changing speed mid-shot can jump to a different phase.

[Overlays.rpp](demo/Overlays.rpp) switches overlays every 2.5 seconds. Press Home and Space to play it. LiveGrade 1.3 opens older projects with overlays off. Projects saved in 1.3 require that version or later.

### Transitions

Open [Transitions.rpp](demo/Transitions.rpp), press Home, then Space. The five-second loop reveals a neon title, then wipes from a striped guitar to a purple V. Try changing **Transition** during playback. The example already has a **Progress** envelope. [See the controls in REAPER](demo/LiveGrade-Transitions.mp4).

1. Put two overlapping video items on separate tracks, with LiveGrade on the first video track in REAPER's processing order. The first two inputs supply A and B. Soloing one track can remove the other input.
2. Set **Transition to** to **Second input**, or choose **Black** for a single-clip transition. With Second input selected and only one visible source, the picture stays on that source. LiveGrade center-crops B to fill A's frame.
3. Pick **Dissolve**, **Diagonal**, **Iris**, **Liquid wave**, **Mosaic**, **Slide**, **Zoom**, **Glitch** or **Light leak**. Move **Progress** from 0% (A) to 100% (B). Reverse the ramp for the opposite direction. **Edge softness** feathers Diagonal, Iris, Liquid wave, Mosaic, Glitch and Light leak.
4. To play the transition automatically, touch **Progress**, choose **Param > Show track envelope** and put a 0% point at the start of the overlap and a 100% point at the end. Use the space between the points to control speed. Audio fades are separate.

### Styled titles

Pick a **Text style** and **Text color** after entering your title. Try **Neon** with Ice blue and a low background level, **Retro 3D** with Gold, **Cinema serif** with White, or **Outline** for a busy shot. **Accent bar**, **Typewriter** and **Classic** round out the styles. For a left-to-right entrance, automate **Text reveal** from 0% to 100%. For a fade, automate **Text opacity**.

Titles appear over the finished transition. Each instance stores one line of text. Long lines are shortened to fit. Size is relative to frame height, and position ranges from one edge of the usable area to the other. The background follows the title. Projects saved with LiveGrade 1.0 load with Classic white titles and transitions off. Use 1.1 or later when reopening projects saved with the new controls.

## Bloodshot action (Linux)

Save the project in a writable folder. Select one normal-speed, constant-frame-rate H.264 MP4 item and press `?` to open the Actions list. Run **Bloodshot: Render video effect as new take**. Enter `warm`, `cool`, `lift`, `contrast`, `blur` or `grain` and a strength from 1 to 100. REAPER waits for the render, so try a short selection split into its own item first.

The action renders the source trim, rounded to video frames. It does not bake in REAPER FX, fades or take settings. It writes a new MP4 in the project media directory and activates it as a new take. The first audio stream is trimmed and re-encoded to AAC when present. Use `T` to cycle takes or Undo to revert the item. Undo leaves the rendered file on disk.

The action uses `~/Projects/reaper-video-effects/render_take.py`, `~/Projects/bloodshot/target/bloodshot`, WGPU under `target/wgpu-29`, Vulkan and system FFmpeg 9.1. Keep both project folders in place. To register manually use Actions > Show action list > New action > Load ReaScript and choose `Bloodshot.lua`. The render tests require these dependencies.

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
