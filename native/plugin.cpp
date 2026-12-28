#include <clap/clap.h>
#include "engine.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <span>
#include <glib.h>
using INT_PTR = intptr_t;
#define WDL_FIXALIGN
#include "video_processor.h"

namespace {
// Linux ABI of the four fields published in sdk/reaper_plugin.h.
struct ReaperHost {
  int version;
  void *window;
  int (*reg)(const char *, void *);
  void *(*api)(const char *);
};
using Video = IREAPERVideoProcessor;
using Frame = IVideoFrame;
using Plugin = const clap_plugin_t *;
using Host = const clap_host_t *;
constexpr int rgba = 0x52474241;
constexpr const char *features[] = {CLAP_PLUGIN_FEATURE_AUDIO_EFFECT, CLAP_PLUGIN_FEATURE_STEREO,
                                    nullptr};
const clap_plugin_descriptor_t descriptor = {CLAP_VERSION,
                                             "local.reaper.livegrade",
                                             "LiveGrade",
                                             "Video Effects",
                                             "",
                                             "",
                                             "",
                                             "1.3.0",
                                             "Live Vulkan color and text for REAPER",
                                             features};
struct Control {
  const char *name;
  double initial;
  std::span<const char *const> choices{};
};
enum Param {
  Exposure,
  Contrast,
  Saturation,
  Warmth,
  Vignette,
  Opacity,
  Size,
  X,
  Y,
  Backing,
  Edit,
  Style,
  Ink,
  Reveal,
  Transition,
  Progress,
  Softness,
  Target,
  Look,
  Mix,
  Scale,
  Speed,
  Overlay,
  OverlayMix,
  OverlayScale,
  OverlaySpeed,
  Count
};
constexpr const char *styles[] = {"Classic",    "Cinema serif", "Outline",   "Neon",
                                  "Typewriter", "Retro 3D",     "Accent bar"};
constexpr const char *inks[] = {"White", "Ice blue", "Gold",     "Hot pink",
                                "Lime",  "Coral",    "Lavender", "Ink black"};
constexpr const char *transitions[] = {"Off",    "Dissolve", "Diagonal", "Iris",   "Liquid wave",
                                       "Mosaic", "Slide",    "Zoom",     "Glitch", "Light leak"};
constexpr const char *targets[] = {"Second input", "Black"};
constexpr const char *looks[] = {"Off",        "Prism Split", "Kaleidoscope", "Liquid Glass", "VHS",
                                 "Neon Edges", "Halftone",    "Thermal",      "Starburst"};
constexpr const char *overlays[] = {"Off", "Embers", "Snow", "Rain", "Bokeh",
                                    "Aurora", "Laser Fan", "Film Burn", "Hyperspace"};
constexpr Control controls[Count] = {{"Exposure", .5},
                                     {"Contrast", .5},
                                     {"Saturation", .5},
                                     {"Warmth", .5},
                                     {"Vignette", 0},
                                     {"Text opacity", 1},
                                     {"Text size", .3},
                                     {"Text horizontal", .5},
                                     {"Text vertical", .88},
                                     {"Text background", .65},
                                     {"Text overlay", 0},
                                     {"Text style", 0, styles},
                                     {"Text color", 0, inks},
                                     {"Text reveal", 1},
                                     {"Transition", 0, transitions},
                                     {"Progress", 0},
                                     {"Edge softness", .25},
                                     {"Transition to", 0, targets},
                                     {"Creative effect", 0, looks},
                                     {"Effect mix", 1},
                                     {"Effect scale", .5},
                                     {"Motion speed", .5},
                                     {"Overlay", 0, overlays},
                                     {"Overlay mix", .75},
                                     {"Overlay scale", .5},
                                     {"Overlay speed", .5}};
/** @brief CLAP controls and REAPER envelopes share the same plain range. */
double maximum(int id) { return controls[id].choices.empty() ? 1. : controls[id].choices.size() - 1.; }
/** @brief Normalize a host value once, before selecting a shader or interpolating a slider. */
double normalized(int id, double plain) { return std::clamp(plain / maximum(id), 0., 1.); }
/** @brief Resolve a video-time menu selection to its shader index. */
int choice(int id, double value) { return int(std::round(value * maximum(id))); }
struct Saved {
  char tag[8] = "LGv4";
  double values[Style]{};
  char text[1024]{};
  double extra[Count - Style]{};
};
struct Release {
  /** @brief Give a borrowed video reference back to REAPER. */
  void operator()(Frame *frame) const { frame->Release(); }
};
struct Fx {
  clap_plugin_t plugin{};
  Host host;
  std::atomic<double> values[Count]{};
  std::atomic<bool> pending = false;
  std::mutex lock;
  std::string text;
  bool (*prompt)(const char *, int, const char *, char *, int) = nullptr;
  void (*refresh)() = nullptr;
  std::unique_ptr<Engine> engine;
  std::unique_ptr<Video> video;
  bool first = true, failed = false;

  /** @brief Seed the controls before the host queries the first frame. */
  explicit Fx(Host h) : host(h) {
    for (int i = 0; i < Count; i++)
      values[i] = controls[i].initial;
  }
};
/** @brief Resolve the instance associated with this CLAP handle. */
Fx &fx(Plugin p) { return *static_cast<Fx *>(p->plugin_data); }

/** @brief Match the plain values REAPER substitutes when an envelope is active. */
bool parameter(Video *proc, int index, double *value) {
  if (index < 0 || index >= Count || !value)
    return false;
  *value = static_cast<Fx *>(proc->userdata)->values[index].load() * maximum(index);
  return true;
}

/** @brief Render a distinct output frame using automation at the video clock. */
Frame *processFrame(Video *proc, const double *params, int n, double projectTime, double, int) {
  auto &f = *static_cast<Fx *>(proc->userdata);
  std::unique_ptr<Frame, Release> src(proc->renderInputVideoFrame(0, rgba));
  if (!src)
    return nullptr;
  std::scoped_lock guard(f.lock);
  if (f.failed)
    return nullptr;
  try {
    if (src->get_fmt() != rgba)
      throw std::runtime_error("REAPER did not supply RGBA");
    int w = src->get_w(), h = src->get_h();
    double v[Count]{};
    for (int i = 0; i < Count; i++)
      v[i] = params && n > i + 1 ? normalized(i, params[i + 1]) : f.values[i].load();
    Grade g;
    g.exposure = std::exp2(4 * v[Exposure] - 2);
    g.contrast = 2 * v[Contrast];
    g.saturation = 2 * v[Saturation];
    g.warmth = 2 * v[Warmth] - 1;
    g.vignette = v[Vignette];
    g.opacity = v[Opacity];
    g.backing = v[Backing];
    g.x = v[X];
    g.y = v[Y];
    g.size = .02 + .20 * v[Size];
    g.style = choice(Style, v[Style]);
    g.ink = choice(Ink, v[Ink]);
    g.reveal = v[Reveal];
    g.transition = choice(Transition, v[Transition]);
    g.progress = v[Progress];
    g.softness = v[Softness];
    g.look = choice(Look, v[Look]);
    g.mix = v[Mix];
    g.scale = v[Scale];
    // Use project time so scrubbing and offline rendering reproduce the same motion.
    g.time = projectTime * (2 * v[Speed]);
    g.overlay = choice(Overlay, v[Overlay]);
    g.overlayMix = v[OverlayMix];
    g.overlayScale = v[OverlayScale];
    g.overlayTime = projectTime * (2 * v[OverlaySpeed]);
    g.wet = params && n > 0 ? std::clamp(params[0], 0., 1.) : 1.;
    std::unique_ptr<Frame, Release> next;
    SecondFrame second;
    if (g.transition && g.progress > 0 && !choice(Target, v[Target])) {
      // Outside the overlap there is only one visible clip. Keep it on screen.
      if (proc->getNumInputs() > 1)
        next.reset(proc->renderInputVideoFrame(1, rgba));
      if (!next)
        g.transition = 0;
      else {
        if (next->get_fmt() != rgba)
          throw std::runtime_error("Invalid second input format");
        second = {next->get_bits(), next->get_w(), next->get_h(), next->get_rowspan()};
      }
    }
    if (f.first) {
      std::fprintf(stderr, "level=info event=livegrade_mix inputs=%d transition=%d style=%d ink=%d\n",
                   proc->getNumInputs(), g.transition, g.style, g.ink);
      std::fprintf(stderr, "level=info event=livegrade_frame w=%d h=%d params=%d wet=%g exposure=%g\n",
                   w, h, n, g.wet, g.exposure);
      f.first = false;
    }
    if (!g.wet)
      return src.release();
    std::unique_ptr<Frame, Release> out(proc->newVideoFrame(w, h, rgba));
    if (!out)
      throw std::runtime_error("Video frame allocation failed");
    f.engine->render(src->get_bits(), out->get_bits(), w, h, src->get_rowspan(), out->get_rowspan(), g,
                     f.text, second);
    return out.release();
  } catch (const std::exception &e) {
    f.failed = true;
    std::fprintf(stderr, "level=error event=livegrade_frame reason=\"%s\"\n", e.what());
    return nullptr;
  }
}

/** @brief Bind the REAPER-specific video processor to the owning FX instance. */
bool init(Plugin p) {
  auto &f = fx(p);
  auto *r = static_cast<const ReaperHost *>(f.host->get_extension(f.host, "cockos.reaper_extension"));
  if (!r || !r->api)
    return false;
  auto context = reinterpret_cast<void *(*)(Host, int)>(r->api("clap_get_reaper_context"));
  auto create = reinterpret_cast<Video *(*)(void *, int)>(r->api("video_CreateVideoProcessor"));
  f.prompt = reinterpret_cast<decltype(f.prompt)>(r->api("GetUserInputs"));
  f.refresh = reinterpret_cast<decltype(f.refresh)>(r->api("UpdateTimeline"));
  auto *parent = context ? context(f.host, 4) : nullptr;
  if (!parent || !create || !f.prompt || !f.refresh) {
    std::fprintf(stderr, "level=error event=livegrade_api parent=%p create=%d\n", parent, bool(create));
    return false;
  }
  try {
    f.engine = std::make_unique<Engine>();
    f.video.reset(create(parent, Video::REAPER_VIDEO_PROCESSOR_VERSION));
    if (!f.video)
      throw std::runtime_error("REAPER video processor unavailable");
    f.video->userdata = &f;
    f.video->get_parameter_value = parameter;
    f.video->process_frame = processFrame;
    return true;
  } catch (const std::exception &e) {
    std::fprintf(stderr, "level=error event=livegrade_init reason=\"%s\"\n", e.what());
    return false;
  }
}

/** @brief Apply CLAP events without allocating or calling the GPU on the audio thread. */
void flush(Plugin p, const clap_input_events_t *events, const clap_output_events_t *) {
  if (!events)
    return;
  auto &f = fx(p);
  for (uint32_t i = 0; i < events->size(events); i++) {
    auto *head = events->get(events, i);
    if (head->space_id != CLAP_CORE_EVENT_SPACE_ID || head->type != CLAP_EVENT_PARAM_VALUE ||
        head->size < sizeof(clap_event_param_value_t))
      continue;
    auto *e = reinterpret_cast<const clap_event_param_value_t *>(head);
    if (e->param_id >= Count || !std::isfinite(e->value))
      continue;
    if (e->param_id == Edit) {
      if (e->value >= .5 && !f.pending.exchange(true))
        f.host->request_callback(f.host);
    } else
      f.values[e->param_id] = normalized(e->param_id, e->value);
  }
}

/** @brief Use REAPER's own UTF-8 editor outside the processing threads. */
void mainThread(Plugin p) {
  auto &f = fx(p);
  if (!f.pending.load())
    return;
  char buf[1024]{};
  {
    std::scoped_lock guard(f.lock);
    std::snprintf(buf, sizeof(buf), "%s", f.text.c_str());
  }
  if (f.prompt("LiveGrade: edit title", 1, "Text (blank hides),extrawidth=300", buf, sizeof(buf))) {
    {
      std::scoped_lock guard(f.lock);
      f.text = buf;
    }
    auto *state = static_cast<const clap_host_state_t *>(f.host->get_extension(f.host, CLAP_EXT_STATE));
    if (state)
      state->mark_dirty(f.host);
    f.refresh();
  }
  f.pending = false;
  auto *h = static_cast<const clap_host_params_t *>(f.host->get_extension(f.host, CLAP_EXT_PARAMS));
  if (h)
    h->rescan(f.host, CLAP_PARAM_RESCAN_VALUES | CLAP_PARAM_RESCAN_TEXT);
}

/** @brief Expose stereo pass-through with no synthesis, mixing or latency. */
clap_process_status process(Plugin p, const clap_process_t *block) {
  flush(p, block->in_events, block->out_events);
  if (block->audio_inputs_count && block->audio_outputs_count) {
    const auto &in = block->audio_inputs[0];
    auto &out = block->audio_outputs[0];
    out.constant_mask = in.constant_mask;
    for (uint32_t c = 0; c < std::min(in.channel_count, out.channel_count); c++) {
      if (in.data32 && out.data32 && in.data32[c] != out.data32[c])
        std::memcpy(out.data32[c], in.data32[c], block->frames_count * sizeof(float));
      if (in.data64 && out.data64 && in.data64[c] != out.data64[c])
        std::memcpy(out.data64[c], in.data64[c], block->frames_count * sizeof(double));
    }
  }
  return CLAP_PROCESS_CONTINUE;
}

/** @brief Write a fixed versioned snapshot, accounting for partial stream writes. */
bool save(Plugin p, const clap_ostream_t *stream) {
  Saved state{};
  auto &f = fx(p);
  {
    std::scoped_lock guard(f.lock);
    for (int i = 0; i < Style; i++)
      state.values[i] = f.values[i];
    for (int i = Style; i < Count; i++)
      state.extra[i - Style] = f.values[i];
    std::snprintf(state.text, sizeof(state.text), "%s", f.text.c_str());
  }
  size_t offset = 0;
  while (offset < sizeof(state)) {
    auto n = stream->write(stream, reinterpret_cast<char *>(&state) + offset, sizeof(state) - offset);
    if (n <= 0)
      return false;
    offset += n;
  }
  return true;
}
/** @brief Reject invalid state before changing any control or caption. */
bool load(Plugin p, const clap_istream_t *stream) {
  Saved state{};
  size_t offset = 0;
  for (int i = Style; i < Count; i++)
    state.extra[i - Style] = controls[i].initial;
  size_t required = offsetof(Saved, extra);
  while (offset < required) {
    auto n = stream->read(stream, reinterpret_cast<char *>(&state) + offset, required - offset);
    if (n <= 0)
      return false;
    offset += n;
    if (offset == offsetof(Saved, extra)) {
      if (!std::memcmp(state.tag, "LGv4", 5))
        required = sizeof(state);
      else if (!std::memcmp(state.tag, "LGv3", 5))
        required += (Overlay - Style) * sizeof(double);
      else if (!std::memcmp(state.tag, "LGv2", 5))
        required += (Look - Style) * sizeof(double);
      else if (std::memcmp(state.tag, "LGv1", 5))
        return false;
    }
  }
  if (state.text[1023] || !g_utf8_validate(state.text, -1, nullptr))
    return false;
  for (double value : state.values)
    if (!(value >= 0 && value <= 1))
      return false;
  for (double value : state.extra)
    if (!(value >= 0 && value <= 1))
      return false;
  auto &f = fx(p);
  {
    std::scoped_lock guard(f.lock);
    f.text = state.text;
    for (int i = 0; i < Edit; i++)
      f.values[i] = state.values[i];
    for (int i = Style; i < Count; i++)
      f.values[i] = state.extra[i - Style];
  }
  auto *h = static_cast<const clap_host_params_t *>(f.host->get_extension(f.host, CLAP_EXT_PARAMS));
  if (h)
    h->rescan(f.host, CLAP_PARAM_RESCAN_VALUES | CLAP_PARAM_RESCAN_TEXT);
  return true;
}

/** @brief Report a single paired audio bus. */
uint32_t ports(Plugin, bool) { return 1; }
/** @brief Describe the stereo in-place pair. */
bool port(Plugin, uint32_t index, bool input, clap_audio_port_info_t *out) {
  if (index)
    return false;
  *out = {};
  std::strcpy(out->name, input ? "Input" : "Output");
  out->channel_count = 2;
  out->port_type = CLAP_PORT_STEREO;
  out->flags = CLAP_AUDIO_PORT_IS_MAIN | CLAP_AUDIO_PORT_SUPPORTS_64BITS |
               CLAP_AUDIO_PORT_REQUIRES_COMMON_SAMPLE_SIZE;
  return true;
}
/** @brief Report the number of knobs. */
uint32_t count(Plugin) { return Count; }
/** @brief Keep the dialog trigger out of automation envelopes. */
bool info(Plugin, uint32_t index, clap_param_info_t *out) {
  if (index >= Count)
    return false;
  *out = {};
  out->id = index;
  out->flags = index == Edit ? CLAP_PARAM_IS_STEPPED : CLAP_PARAM_IS_AUTOMATABLE;
  if (!controls[index].choices.empty())
    out->flags |= CLAP_PARAM_IS_STEPPED | CLAP_PARAM_IS_ENUM;
  out->max_value = maximum(index);
  out->default_value = controls[index].initial;
  std::strcpy(out->name, controls[index].name);
  return true;
}
/** @brief Return the current parameter value. */
bool get(Plugin p, clap_id id, double *out) {
  if (id >= Count)
    return false;
  *out = fx(p).values[id] * maximum(id);
  return true;
}
/** @brief Format normalized controls as display units. */
bool format(Plugin, clap_id id, double value, char *buf, uint32_t size) {
  if (id >= Count || !size)
    return false;
  if (!controls[id].choices.empty()) {
    if (!std::isfinite(value) || value < 0 || value > maximum(id))
      return false;
    std::snprintf(buf, size, "%s", controls[id].choices[std::lround(value)]);
  } else if (id == Edit)
    std::snprintf(buf, size, "%s", value > .5 ? "Edit..." : "Title");
  else if (id == Exposure)
    std::snprintf(buf, size, "%+.2f EV", 4 * value - 2);
  else {
    if (id == Contrast || id == Saturation)
      value *= 2;
    if (id == Warmth)
      value = 2 * value - 1;
    if (id == Size)
      value = .02 + .2 * value;
    std::snprintf(buf, size, "%.1f%%", value * 100);
  }
  return true;
}
/** @brief Parse typed percentages or exposure stops. */
bool parse(Plugin, clap_id id, const char *text, double *out) {
  if (id == Edit || id >= Count)
    return false;
  if (!controls[id].choices.empty()) {
    for (size_t i = 0; i < controls[id].choices.size(); i++)
      if (!g_ascii_strcasecmp(text, controls[id].choices[i])) {
        *out = i;
        return true;
      }
    return false;
  }
  char *end = nullptr;
  double value = g_ascii_strtod(text, &end);
  if (end == text || (*end && std::strcmp(end, id == Exposure ? " EV" : "%")))
    return false;
  value = id == Exposure ? (value + 2) / 4 : value / 100;
  if (id == Contrast || id == Saturation)
    value /= 2;
  if (id == Warmth)
    value = (value + 1) / 2;
  if (id == Size)
    value = (value - .02) / .2;
  if (!std::isfinite(value) || value < -1e-8 || value > 1.00000001)
    return false;
  *out = std::clamp(value, 0., 1.);
  return true;
}
/** @brief Provide stable extension tables. */
const void *extension(Plugin, const char *id) {
  static const clap_plugin_params_t params{count, info, get, format, parse, flush};
  static const clap_plugin_audio_ports_t audio{ports, port};
  static const clap_plugin_state_t state{save, load};
  if (!std::strcmp(id, CLAP_EXT_PARAMS))
    return &params;
  if (!std::strcmp(id, CLAP_EXT_AUDIO_PORTS))
    return &audio;
  if (!std::strcmp(id, CLAP_EXT_STATE))
    return &state;
  return nullptr;
}
/** @brief Video processing persists while transport is stopped. */
bool activate(Plugin, double, uint32_t, uint32_t) { return true; }
/** @brief No audio history is retained between blocks. */
void idle(Plugin) {}
/** @brief Audio pass-through is always ready. */
bool start(Plugin) { return true; }
/** @brief Unregister the video callback before releasing the GPU. */
void destroy(Plugin p) { delete &fx(p); }
/** @brief Allocate one independent effect. */
Plugin create(const clap_plugin_factory_t *, Host host, const char *id) {
  if (std::strcmp(id, descriptor.id) || !clap_version_is_compatible(host->clap_version))
    return nullptr;
  auto *f = new (std::nothrow) Fx(host);
  if (!f)
    return nullptr;
  f->plugin = {&descriptor, f,    init, destroy, activate,  idle,
               start,       idle, idle, process, extension, mainThread};
  return &f->plugin;
}
/** @brief Enumerate the single effect. */
uint32_t total(const clap_plugin_factory_t *) { return 1; }
/** @brief Supply metadata without GPU initialization during scans. */
const clap_plugin_descriptor_t *describe(const clap_plugin_factory_t *, uint32_t i) {
  return i ? nullptr : &descriptor;
}
/** @brief Expose the standard factory. */
const void *factory(const char *id) {
  static const clap_plugin_factory_t api{total, describe, create};
  return std::strcmp(id, CLAP_PLUGIN_FACTORY_ID) ? nullptr : &api;
}
/** @brief No global resources are needed at load time. */
bool openLibrary(const char *) { return true; }
/** @brief Instance destruction releases all resources. */
void closeLibrary() {}
} // namespace
extern "C" CLAP_EXPORT const clap_plugin_entry_t clap_entry = {CLAP_VERSION, openLibrary, closeLibrary,
                                                               factory};
