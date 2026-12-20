#ifndef BOSON_SRC_OVERLAY_H_
#define BOSON_SRC_OVERLAY_H_

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>

#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "alert.h"
#include "overlay-layout.h"
#include "screen-layout.h"
#include "theme.h"

// Draws the overlay: the current alert as a card near the top, and a status
// bar along the bottom with two lines (the app's status, e.g. the Twitch
// sign-in code, and a detail, e.g. the latest event), placed by an
// OverlayLayout (landscape or portrait), in a Theme's colours and fonts.
// Text is drawn at the output's real
// pixel size, so it stays sharp at any size or density.
class Overlay {
 public:
  // Returns null, after logging why, if SDL_ttf or the theme's fonts can't
  // be loaded. `design` is usually one of `theme`'s layouts.
  static std::unique_ptr<Overlay> Create(SDL_Renderer* renderer,
                                         const OverlayLayout& design,
                                         const Theme& theme);
  ~Overlay();

  Overlay(const Overlay&) = delete;
  Overlay& operator=(const Overlay&) = delete;

  void SetStatus(const std::string& text);
  void SetDetail(const std::string& text);
  // The status bar shows by default; hide it to keep it out of a capture.
  void set_status_visible(bool visible) { status_visible_ = visible; }
  bool status_visible() const { return status_visible_; }

  // Draws `alert` (null for none) and the status bar for the renderer's
  // current output size.
  void Draw(SDL_Renderer* renderer, const Alert* alert);
  // Draws only `alert` (null for none): the opaque part, for Spout.
  void DrawAlert(SDL_Renderer* renderer, const Alert* alert);
  // Draws only the status bar, if it's visible.
  void DrawStatusBar(SDL_Renderer* renderer);

 private:
  // A font at `base_size` points on the 1280x720 canvas.
  struct Font {
    TTF_Font* font = nullptr;
    float base_size = 0;
  };

  // One of the theme's images, drawn as a 9-slice; a null texture (none, or
  // one that couldn't be loaded) means the element's colours are drawn.
  struct Image {
    SDL_Texture* texture = nullptr;  // Owned; freed by ~Overlay().
    ThemeImage image;

    void Load(SDL_Renderer* renderer,
              const std::optional<ThemeImage>& theme_image);
    // Fills `rect`.
    void Draw(SDL_Renderer* renderer, const ScreenLayout& layout,
              const SDL_FRect& rect) const;
  };

  Overlay(const OverlayLayout& design, Theme theme)
      : design_(design), theme_(std::move(theme)) {}
  bool Load();
  // The layout for the renderer's output, with fonts sized for it; nullopt
  // if the size is unknown.
  std::optional<ScreenLayout> Layout(SDL_Renderer* renderer);
  void Rescale(const ScreenLayout& layout);
  void ShowAlert(const Alert& alert);
  // Draws `alert`, which must be shown_alert_ (title_ and message_ hold it).
  void DrawCard(SDL_Renderer* renderer, const ScreenLayout& layout,
                const Alert& alert) const;
  void DrawBar(SDL_Renderer* renderer, const ScreenLayout& layout) const;

  OverlayLayout design_;
  Theme theme_;
  bool ttf_initialized_ = false;
  TTF_TextEngine* engine_ = nullptr;
  Font status_font_;
  Font detail_font_;
  Font title_font_;
  Font message_font_;
  TTF_Text* status_ = nullptr;
  TTF_Text* detail_ = nullptr;
  TTF_Text* title_ = nullptr;
  TTF_Text* message_ = nullptr;
  Image card_image_;
  Image status_bar_image_;

  float scale_ = 0;  // The layout scale the fonts are sized for.
  std::optional<Alert> shown_alert_;
  bool status_visible_ = true;
};

#endif  // BOSON_SRC_OVERLAY_H_
