#include "screen-layout.h"

#include <algorithm>

ScreenLayout ScreenLayout::Fit(int width, int height, float canvas_width,
                               float canvas_height) {
  ScreenLayout layout;
  if (width <= 0 || height <= 0 || canvas_width <= 0 || canvas_height <= 0) {
    return layout;
  }
  layout.scale = std::min(static_cast<float>(width) / canvas_width,
                          static_cast<float>(height) / canvas_height);
  layout.offset_x =
      (static_cast<float>(width) - canvas_width * layout.scale) / 2;
  layout.offset_y =
      (static_cast<float>(height) - canvas_height * layout.scale) / 2;
  return layout;
}
