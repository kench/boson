#ifndef BOSON_SRC_SCREEN_LAYOUT_H_
#define BOSON_SRC_SCREEN_LAYOUT_H_

// The overlay is designed on a canvas (1280x720, or 720x1280 for vertical;
// see OverlayLayout). This maps canvas units to output pixels: scaled to fit
// and centred, so text can be drawn at the real pixel size instead of being
// stretched.
struct ScreenLayout {
  // Fits a `canvas_width` x `canvas_height` canvas into an output of
  // `width` x `height` pixels.
  static ScreenLayout Fit(int width, int height, float canvas_width,
                          float canvas_height);

  float X(float canvas_x) const { return offset_x + canvas_x * scale; }
  float Y(float canvas_y) const { return offset_y + canvas_y * scale; }
  float Size(float canvas_size) const { return canvas_size * scale; }

  float scale = 1;
  float offset_x = 0;
  float offset_y = 0;
};

#endif  // BOSON_SRC_SCREEN_LAYOUT_H_
