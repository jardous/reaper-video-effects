#pragma once
#include <memory>
#include <string>

struct Grade {
  float exposure = 1, contrast = 1, saturation = 1, warmth = 0, vignette = 0;
  float opacity = 1, backing = .6f, wet = 1, x = .5f, y = .88f, size = .08f;
  int style = 0, ink = 0, transition = 0;
  float progress = 0, softness = .25f, reveal = 1;
  int look = 0;
  float mix = 1, scale = .5f, time = 0;
  int overlay = 0;
  float overlayMix = .75f, overlayScale = .5f, overlayTime = 0;
};

struct SecondFrame {
  const void *data = nullptr;
  int width = 0, height = 0, pitch = 0;
};

class Engine {
  struct Impl;
  std::unique_ptr<Impl> impl;

public:
  /** @brief Create the Vulkan compute pipeline. @throw std::runtime_error if unavailable. */
  Engine();
  /** @brief Release the pipeline after the last synchronous dispatch. */
  ~Engine();
  /** @brief Render a strided REAPER frame without writing to the original.
   * @param input Host source. @param output Host destination.
   * @param w Width. @param h Height. @param inPitch Source bytes per row.
   * @param outPitch Destination bytes per row. @param grade Controls.
   * @param caption UTF-8 title. @param second Optional transition destination.
   * @throw std::exception on invalid buffers or device errors.
   */
  void render(const void *input, void *output, int w, int h, int inPitch, int outPitch, Grade grade,
              const std::string &caption, SecondFrame second = {});
};
