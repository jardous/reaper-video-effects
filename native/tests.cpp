#include "engine.hpp"
#include <gtest/gtest.h>
#include <chrono>
#include <vector>

namespace {
/** @brief Check layered playback, deterministic seeking, scale limits, alpha and bypass. */
TEST(Video, Overlays) {
  Engine e;
  constexpr int w = 241, h = 135;
  std::vector<unsigned> src(w * h, 0x7f524332), base(src.size()), a(src.size()), b(src.size());
  Grade g;
  g.look = 4;
  g.time = 2;
  e.render(src.data(), base.data(), w, h, w * 4, w * 4, g, "LIVE");
  for (int id = 1; id <= 8; ++id) {
    SCOPED_TRACE(id);
    g.overlay = id;
    g.overlayMix = 0;
    e.render(src.data(), a.data(), w, h, w * 4, w * 4, g, "LIVE");
    ASSERT_EQ(a, base);
    g.overlayMix = 1;
    for (float scale : {0.f, 1.f}) {
      g.overlayScale = scale;
      g.overlayTime = 0;
      e.render(src.data(), a.data(), w, h, w * 4, w * 4, g, "LIVE");
      ASSERT_NE(a, base);
      g.overlayTime = 1.25;
      e.render(src.data(), b.data(), w, h, w * 4, w * 4, g, "LIVE");
      ASSERT_NE(a, b);
      g.overlayTime = 0;
      e.render(src.data(), b.data(), w, h, w * 4, w * 4, g, "LIVE");
      ASSERT_EQ(a, b);
      for (auto pixel : b)
        ASSERT_EQ(pixel >> 24, 0x7fu);
    }
  }
}

/** @brief Exercise bypass, animation, frame seeking, mix and alpha on an odd-sized patterned image. */
TEST(Video, CreativeEffects) {
  Engine e;
  constexpr int w = 129, h = 91;
  std::vector<unsigned> input(w * h), out(w * h), first(w * h);
  for (int i = 0; i < w * h; i++)
    input[i] = 0x7f000000u | ((i * 539117u) & 0xffffffu);
  Grade g;
  for (int look = 1; look <= 8; look++) {
    SCOPED_TRACE(look);
    g.look = look;
    g.mix = 0;
    e.render(input.data(), out.data(), w, h, w * 4, w * 4, g, "");
    ASSERT_EQ(input, out);
    g.mix = 1;
    g.time = 0;
    e.render(input.data(), first.data(), w, h, w * 4, w * 4, g, "");
    EXPECT_NE(input, first);
    g.time = 1.75;
    e.render(input.data(), out.data(), w, h, w * 4, w * 4, g, "");
    if (look == 6 || look == 7)
      EXPECT_EQ(first, out);
    else
      EXPECT_NE(first, out);
    g.time = 0;
    e.render(input.data(), out.data(), w, h, w * 4, w * 4, g, "");
    EXPECT_EQ(out, first);
    g.mix = .5;
    e.render(input.data(), out.data(), w, h, w * 4, w * 4, g, "");
    for (int i = 0; i < w * h; i++) {
      ASSERT_EQ(out[i] >> 24, 0x7fu);
      ASSERT_NEAR(float(out[i] & 255), .5f * ((first[i] & 255) + (input[i] & 255)), 1);
    }
  }
}

/** @brief Measure real two-input dispatches with a styled title at 720p. */
TEST(Video, CreativeTiming) {
  Engine e;
  constexpr int w = 1280, h = 720;
  std::vector<unsigned> src(w * h, 0xffc88270u), dst(w * h), other(w * h, 0xff1055eau);
  SecondFrame next{other.data(), w, h, w * 4};
  Grade g;
  g.transition = 4;
  g.progress = .5;
  g.style = 3;
  g.ink = 1;
  for (int i = 1; i <= 8; i++) {
    g.look = i;
    e.render(src.data(), dst.data(), w, h, w * 4, w * 4, g, "LIVE", next);
    auto start = std::chrono::steady_clock::now();
    for (int j = 0; j < 12; j++) {
      g.time = j / 24.f;
      e.render(src.data(), dst.data(), w, h, w * 4, w * 4, g, "LIVE", next);
    }
    double ms =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    std::printf("720p effect %d + liquid wave + neon: %.2f ms/frame\n", i, ms / 12);
  }
}
/** @brief Verify exact transition endpoints, black destination, repeatability and padded image rows. */
TEST(Video, Transitions) {
  Engine e;
  constexpr int w = 129, h = 99;
  std::vector<unsigned> a(w * h, 0xfffc3311), b(98 * 67, 0xff1166ee), out(w * h), repeat(w * h);
  SecondFrame next{b.data(), 95, 67, 98 * 4};
  Grade g;
  for (int mode = 1; mode <= 9; mode++) {
    SCOPED_TRACE(mode);
    g.transition = mode;
    g.progress = 0;
    e.render(a.data(), out.data(), w, h, w * 4, w * 4, g, "", next);
    EXPECT_EQ(out, a);
    g.progress = 1;
    e.render(a.data(), out.data(), w, h, w * 4, w * 4, g, "", next);
    EXPECT_EQ(std::count(out.begin(), out.end(), b[0]), w * h);
    e.render(a.data(), out.data(), w, h, w * 4, w * 4, g, "");
    EXPECT_EQ(std::count(out.begin(), out.end(), 0xff000000u), w * h);
    g.progress = .5;
    e.render(a.data(), out.data(), w, h, w * 4, w * 4, g, "", next);
    e.render(a.data(), repeat.data(), w, h, w * 4, w * 4, g, "", next);
    EXPECT_EQ(out, repeat);
    EXPECT_NE(out, a);
    EXPECT_LT(std::count(out.begin(), out.end(), b[0]), w * h);
  }
  next.pitch = 1;
  EXPECT_THROW(e.render(a.data(), out.data(), w, h, w * 4, w * 4, g, "", next), std::invalid_argument);
}
/** @brief Exercise font and palette cache invalidation, reveal and clipping. */
TEST(Video, TitleStyles) {
  Engine e;
  std::vector<unsigned> src(512 * 256, 0xff343434), out(src.size()), last;
  Grade g;
  g.size = .16;
  for (int style = 0; style < 7; style++) {
    g.style = style;
    for (int ink = 0; ink < 8; ink++) {
      g.ink = ink;
      e.render(src.data(), out.data(), 512, 256, 2048, 2048, g, "Live / Žilina");
      EXPECT_NE(out, src);
      EXPECT_NE(out, last);
      last = out;
    }
  }
  g.reveal = 0;
  e.render(src.data(), out.data(), 512, 256, 2048, 2048, g, "Live / Žilina");
  EXPECT_EQ(src, out);
}
/** @brief Exercise odd workgroups, row padding, alpha and zero wet. */
TEST(Video, Identity) {
  Engine e;
  std::vector<unsigned> in(40 * 27, 0x78123456), out(40 * 27, 42);
  for (float wet : {0.f, 1.f}) {
    Grade g;
    g.wet = wet;
    if (!wet)
      g.exposure = 2;
    e.render(in.data(), out.data(), 33, 27, 160, 160, g, wet ? "" : "Title");
    for (size_t i = 0; i < out.size(); ++i)
      ASSERT_EQ(out[i], i % 40 < 33 ? in[i] : 42u);
  }
  EXPECT_THROW(e.render(in.data(), out.data(), 33, 27, 30, 160, {}, ""), std::invalid_argument);
}

/** @brief Ensure the caption can move and disappear without changing source pixels. */
TEST(Video, Caption) {
  Engine e;
  std::vector<unsigned> in(640 * 360, 0xff000000), out(in.size());
  Grade g;
  g.y = 0;
  e.render(in.data(), out.data(), 640, 360, 2560, 2560, g, "Živá gitara");
  EXPECT_GT(std::count(out.begin(), out.begin() + 640 * 100, 0xffffffffu), 20);
  g.y = 1;
  e.render(in.data(), out.data(), 640, 360, 2560, 2560, g, "Živá gitara");
  EXPECT_EQ(std::count(out.begin(), out.begin() + 640 * 100, 0xffffffffu), 0);
  EXPECT_GT(std::count(out.end() - 640 * 100, out.end(), 0xffffffffu), 20);
  g.opacity = 0;
  e.render(in.data(), out.data(), 640, 360, 2560, 2560, g, "Živá gitara");
  EXPECT_EQ(out, in);
}

/** @brief Measure end-to-end staging and readback after initial shader setup. */
TEST(Video, GradeAndTiming) {
  Engine e;
  for (int w : {1280, 1920}) {
    int h = w * 9 / 16;
    std::vector<unsigned> in(w * h, 0xff404040), out(in.size());
    Grade g;
    g.exposure = 2;
    e.render(in.data(), out.data(), w, h, w * 4, w * 4, g, "Live");
    EXPECT_EQ(out.front(), 0xff808080u);
    auto start = std::chrono::steady_clock::now();
    for (int n = 0; n < 60; n++) {
      g.x = n / 60.f;
      e.render(in.data(), out.data(), w, h, w * 4, w * 4, g, "Live");
    }
    double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::printf("%dx%d: %.2f ms/frame, %.1f fps\n", w, h, seconds * 1000 / 60, 60 / seconds);
  }
}
} // namespace
