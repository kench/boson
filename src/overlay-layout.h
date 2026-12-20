#ifndef BOSON_SRC_OVERLAY_LAYOUT_H_
#define BOSON_SRC_OVERLAY_LAYOUT_H_

// Where the overlay draws things, in units of a design canvas. ScreenLayout
// maps the canvas to real pixels, so one layout works at any output size.
struct OverlayLayout {
  float canvas_width = 0;
  float canvas_height = 0;

  // The alert card: centred horizontally, `card_top` from the top.
  float card_width = 0;
  float card_top = 0;
  float card_padding = 0;
  float card_accent_width = 0;  // The purple stripe down its left side.
  float title_message_gap = 0;
  float title_size = 0;  // Font sizes, in points on the canvas.
  float message_size = 0;

  // The status bar: full width, `status_bar_height` tall at the bottom.
  float status_bar_height = 0;
  float status_left = 0;
  float status_top = 0;  // From the top of the bar.
  float detail_top = 0;
  float status_size = 0;
  float detail_size = 0;
};

// The main 16:9 overlay.
inline constexpr OverlayLayout kLandscapeLayout = {
    .canvas_width = 1280,
    .canvas_height = 720,
    .card_width = 960,
    .card_top = 48,
    .card_padding = 32,
    .card_accent_width = 10,
    .title_message_gap = 8,
    .title_size = 56,
    .message_size = 34,
    .status_bar_height = 84,
    .status_left = 24,
    .status_top = 8,
    .detail_top = 48,
    .status_size = 30,
    .detail_size = 22,
};

// The 9:16 overlay for vertical streams. The card sits in the upper part of
// the screen: below the top bar of vertical players (TikTok, YouTube Shorts,
// Twitch mobile) and above the buttons down their right side and the
// captions along the bottom.
inline constexpr OverlayLayout kPortraitLayout = {
    .canvas_width = 720,
    .canvas_height = 1280,
    .card_width = 600,
    .card_top = 220,
    .card_padding = 28,
    .card_accent_width = 10,
    .title_message_gap = 8,
    .title_size = 48,
    .message_size = 30,
    .status_bar_height = 84,
    .status_left = 24,
    .status_top = 8,
    .detail_top = 48,
    .status_size = 30,
    .detail_size = 22,
};

#endif  // BOSON_SRC_OVERLAY_LAYOUT_H_
