#include <gtest/gtest.h>
#include <algorithm>

namespace tsd::ui::imgui {

// Mirror the corrected pick-coordinate-to-index logic from
// Viewport::imagePipeline_populate so we can regression-test it.
static int pickIndex(int px, int py, int width, int height)
{
  int x = std::clamp(px, 0, width - 1);
  int y = std::clamp(py, 0, height - 1);
  x = width - 1 - x;
  y = height - 1 - y;
  return y * width + x;
}

TEST(ViewportPick, flippedIndexStaysInBounds)
{
  constexpr int width = 17;
  constexpr int height = 11;

  // The buggy formula mapped the clamped (0,0) corner to an index of
  // width*height, i.e. one element past the end of the buffer.
  EXPECT_EQ(pickIndex(0, 0, width, height),
            (height - 1) * width + (width - 1));
  EXPECT_EQ(pickIndex(width - 1, height - 1, width, height), 0);
  EXPECT_EQ(pickIndex(width, height, width, height), 0);

  for (int x = -1; x <= width + 1; ++x) {
    for (int y = -1; y <= height + 1; ++y) {
      int i = pickIndex(x, y, width, height);
      EXPECT_GE(i, 0);
      EXPECT_LT(i, width * height);
    }
  }
