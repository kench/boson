#ifndef BOSON_SRC_STATUS_BAR_H_
#define BOSON_SRC_STATUS_BAR_H_

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>

#include <memory>
#include <string>

// A bar along the bottom of the window with two lines of text: the app's
// status (e.g. the Twitch sign-in code) and a detail (e.g. the latest event).
class StatusBar {
 public:
  // Returns null, after logging why, if SDL_ttf or the bundled fonts can't
  // be loaded. The app then runs without on-screen text.
  static std::unique_ptr<StatusBar> Create(SDL_Renderer* renderer);
  ~StatusBar();

  StatusBar(const StatusBar&) = delete;
  StatusBar& operator=(const StatusBar&) = delete;

  void SetStatus(const std::string& text);
  void SetDetail(const std::string& text);
  // Draws in the renderer's logical coordinates (1280x720).
  void Draw(SDL_Renderer* renderer) const;

 private:
  StatusBar() = default;

  TTF_TextEngine* engine_ = nullptr;
  TTF_Font* status_font_ = nullptr;
  TTF_Font* detail_font_ = nullptr;
  TTF_Text* status_ = nullptr;
  TTF_Text* detail_ = nullptr;
  bool ttf_initialized_ = false;
};

#endif  // BOSON_SRC_STATUS_BAR_H_
