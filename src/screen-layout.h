#ifndef BOSON_SRC_SCREEN_LAYOUT_H_
#define BOSON_SRC_SCREEN_LAYOUT_H_

// The overlay is designed for a 1280x720 canvas. This maps canvas units to
// window pixels: scaled to fit the window and centred, so text can be drawn
// at the real pixel size instead of being stretched.
struct ScreenLayout {
  static constexpr float kCanvasWidth = 1280;
  static constexpr float kCanvasHeight = 720;

  // Fits the canvas into a window of `width` x `height` pixels.
  static ScreenLayout Fit(int width, int height);

  float X(float canvas_x) const { return offset_x + canvas_x * scale; }
  float Y(float canvas_y) const { return offset_y + canvas_y * scale; }
  float Size(float canvas_size) const { return canvas_size * scale; }

  float scale = 1;
  float offset_x = 0;
  float offset_y = 0;
};

#endif  // BOSON_SRC_SCREEN_LAYOUT_H_
