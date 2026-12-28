// Exercise the real CLAP callbacks without needing a running DAW.
#include "plugin.cpp"
#include <gtest/gtest.h>
#include <vector>

namespace {
/** @brief Mock a host with no optional CLAP extensions. */
const void *noExtensions(Host, const char *) { return nullptr; }
/** @brief Verify knob unit conversion including both extremes. */
TEST(Plugin, Controls) {
  for (int id = 0; id < Edit; id++) {
    for (double value : {0., .5, 1.}) {
      char buf[64]{};
      ASSERT_TRUE(format(nullptr, id, value, buf, sizeof(buf)));
      double parsed = -1;
      ASSERT_TRUE(parse(nullptr, id, buf, &parsed));
      EXPECT_NEAR(parsed, value, 1e-8);
    }
  }
  double parsed;
  EXPECT_FALSE(parse(nullptr, Exposure, "NaN", &parsed));
  EXPECT_FALSE(parse(nullptr, X, "120%", &parsed));
}
struct Stream {
  std::vector<char> data;
  size_t position = 0;
  /** @brief Simulate a host that accepts short writes. */
  static int64_t write(const clap_ostream_t *stream, const void *buf, uint64_t requested) {
    auto &dest = static_cast<Stream *>(stream->ctx)->data;
    auto *bytes = static_cast<const char *>(buf);
    auto n = std::min<uint64_t>(requested, 13);
    dest.insert(dest.end(), bytes, bytes + n);
    return n;
  }
  /** @brief Deliver small blocks, including an explicit end of stream. */
  static int64_t read(const clap_istream_t *stream, void *buf, uint64_t requested) {
    auto &s = *static_cast<Stream *>(stream->ctx);
    auto n = std::min<uint64_t>({requested, 17, s.data.size() - s.position});
    std::memcpy(buf, s.data.data() + s.position, n);
    s.position += n;
    return n;
  }
};
/** @brief Preserve Unicode titles and reject partial and corrupt snapshots atomically. */
TEST(Plugin, ProjectState) {
  clap_host_t host{};
  host.get_extension = noExtensions;
  Fx f(&host);
  f.plugin.plugin_data = &f;
  f.text = "Příliš žluťoučký";
  f.values[Size] = .23;
  f.values[Style] = .5;
  f.values[Transition] = 7. / 9;
  f.values[Look] = .75;
  f.values[Speed] = .17;
  f.values[Overlay] = .875;
  f.values[OverlayMix] = .43;
  Stream stream;
  clap_ostream_t out{&stream, Stream::write};
  clap_istream_t in{&stream, Stream::read};
  ASSERT_TRUE(save(&f.plugin, &out));
  f.text.clear();
  f.values[Size] = .9;
  f.values[Transition] = 0;
  f.values[Look] = 0;
  f.values[Overlay] = 0;
  ASSERT_TRUE(load(&f.plugin, &in));
  EXPECT_EQ(f.text, "Příliš žluťoučký");
  EXPECT_DOUBLE_EQ(f.values[Size].load(), .23);
  EXPECT_DOUBLE_EQ(f.values[Transition].load(), 7. / 9);
  EXPECT_DOUBLE_EQ(f.values[Look].load(), .75);
  EXPECT_DOUBLE_EQ(f.values[Speed].load(), .17);
  EXPECT_DOUBLE_EQ(f.values[Overlay].load(), .875);
  EXPECT_DOUBLE_EQ(f.values[OverlayMix].load(), .43);
  stream.position = 0;
  stream.data.resize(offsetof(Saved, extra) + (Overlay - Style) * sizeof(double));
  EXPECT_FALSE(load(&f.plugin, &in));
  EXPECT_DOUBLE_EQ(f.values[Overlay].load(), .875);
  stream.position = 0;
  stream.data[3] = '3';
  ASSERT_TRUE(load(&f.plugin, &in));
  EXPECT_DOUBLE_EQ(f.values[Look].load(), .75);
  EXPECT_DOUBLE_EQ(f.values[Overlay].load(), 0);
  EXPECT_DOUBLE_EQ(f.values[OverlayMix].load(), .75);
  stream.position = 0;
  stream.data[3] = '2';
  stream.data.resize(offsetof(Saved, extra) + (Look - Style) * sizeof(double));
  ASSERT_TRUE(load(&f.plugin, &in));
  EXPECT_DOUBLE_EQ(f.values[Transition].load(), 7. / 9);
  EXPECT_DOUBLE_EQ(f.values[Look].load(), 0);
  EXPECT_DOUBLE_EQ(f.values[Speed].load(), .5);
  stream.position = 0;
  stream.data[3] = '1';
  stream.data.resize(offsetof(Saved, extra));
  ASSERT_TRUE(load(&f.plugin, &in));
  EXPECT_EQ(f.text, "Příliš žluťoučký");
  EXPECT_DOUBLE_EQ(f.values[Transition].load(), 0.);
  EXPECT_DOUBLE_EQ(f.values[Reveal].load(), 1.);
  f.text = "Keep";
  stream.position = 0;
  stream.data[0] = '?';
  EXPECT_FALSE(load(&f.plugin, &in));
  stream.position = 0;
  stream.data.resize(9);
  EXPECT_FALSE(load(&f.plugin, &in));
  EXPECT_EQ(f.text, "Keep");
}
/** @brief Round trip every menu label and all new continuous control endpoints. */
TEST(Plugin, Menus) {
  for (int id = Style; id < Count; id++) {
    clap_param_info_t meta{};
    ASSERT_TRUE(info(nullptr, id, &meta));
    for (int value = 0; value <= meta.max_value; value++) {
      char buf[128]{};
      ASSERT_TRUE(format(nullptr, id, value, buf, sizeof(buf)));
      double parsed = -1;
      ASSERT_TRUE(parse(nullptr, id, buf, &parsed));
      EXPECT_EQ(parsed, value);
      EXPECT_EQ(choice(id, normalized(id, value)), value);
    }
  }
}
/** @brief Ensure stereo audio is untouched with separate output buffers. */
TEST(Plugin, PassThrough) {
  Fx f(nullptr);
  f.plugin.plugin_data = &f;
  float left[] = {1, .2f}, right[] = {-.5f, 0}, a[2]{}, b[2]{};
  float *inputs[] = {left, right};
  float *outputs[] = {a, b};
  clap_audio_buffer_t input{inputs, nullptr, 2}, output{outputs, nullptr, 2};
  clap_process_t block{};
  block.frames_count = 2;
  block.audio_inputs_count = block.audio_outputs_count = 1;
  block.audio_inputs = &input;
  block.audio_outputs = &output;
  EXPECT_EQ(process(&f.plugin, &block), CLAP_PROCESS_CONTINUE);
  EXPECT_EQ(std::memcmp(left, a, sizeof(a)), 0);
  EXPECT_EQ(std::memcmp(right, b, sizeof(b)), 0);
}
} // namespace
