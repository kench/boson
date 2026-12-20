#include "screen-layout.h"

#include <algorithm>

ScreenLayout ScreenLayout::Fit(int width, int height) {
  ScreenLayout layout;
  if (width <= 0 || height <= 0) {
    return layout;
  }
  layout.scale = std::min(static_cast<float>(width) / kCanvasWidth,
                          static_cast<float>(height) / kCanvasHeight);
  layout.offset_x =
      (static_cast<float>(width) - kCanvasWidth * layout.scale) / 2;
  layout.offset_y =
      (static_cast<float>(height) - kCanvasHeight * layout.scale) / 2;
  return layout;
}
