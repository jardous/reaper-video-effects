#include "engine.hpp"
#include <gtest/gtest.h>
#include <chrono>
#include <vector>

namespace {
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
