#include "status-bar.h"

#include <filesystem>
#include <optional>

#include "resources.h"

namespace {

constexpr char kStatusFontFile[] = "fonts/source-sans/SourceSans3-Semibold.ttf";
constexpr char kDetailFontFile[] = "fonts/source-sans/SourceSans3-Regular.ttf";
constexpr float kStatusFontSize = 30;
constexpr float kDetailFontSize = 22;

// Layout in logical pixels.
constexpr SDL_FRect kBar = {0, 636, 1280, 84};
constexpr float kTextLeft = 24;
constexpr float kStatusTop = 644;
constexpr float kDetailTop = 684;

TTF_Font* OpenFont(const char* relative, float size) {
  const char* base_path = SDL_GetBasePath();
  if (base_path == nullptr) {
    SDL_Log("Couldn't find the app's folder: %s", SDL_GetError());
    return nullptr;
  }
  const std::optional<std::filesystem::path> path =
      FindResource(base_path, relative);
  if (!path) {
    SDL_Log("Couldn't find %s next to the app", relative);
    return nullptr;
  }
  TTF_Font* font = TTF_OpenFont(path->string().c_str(), size);
  if (font == nullptr) {
    SDL_Log("Couldn't open %s: %s", path->string().c_str(), SDL_GetError());
  }
  return font;
}

}  // namespace

std::unique_ptr<StatusBar> StatusBar::Create(SDL_Renderer* renderer) {
  std::unique_ptr<StatusBar> bar(new StatusBar());
  if (!TTF_Init()) {
    SDL_Log("Couldn't initialize SDL_ttf: %s", SDL_GetError());
    return nullptr;
  }
  bar->ttf_initialized_ = true;
  bar->status_font_ = OpenFont(kStatusFontFile, kStatusFontSize);
  bar->detail_font_ = OpenFont(kDetailFontFile, kDetailFontSize);
  if (bar->status_font_ == nullptr || bar->detail_font_ == nullptr) {
    return nullptr;
  }
  bar->engine_ = TTF_CreateRendererTextEngine(renderer);
  if (bar->engine_ == nullptr) {
    SDL_Log("Couldn't create the text engine: %s", SDL_GetError());
    return nullptr;
  }
  bar->status_ = TTF_CreateText(bar->engine_, bar->status_font_, "", 0);
  bar->detail_ = TTF_CreateText(bar->engine_, bar->detail_font_, "", 0);
  if (bar->status_ == nullptr || bar->detail_ == nullptr) {
    SDL_Log("Couldn't create text: %s", SDL_GetError());
    return nullptr;
  }
  TTF_SetTextColor(bar->status_, 255, 255, 255, SDL_ALPHA_OPAQUE);
  TTF_SetTextColor(bar->detail_, 210, 210, 210, SDL_ALPHA_OPAQUE);
  return bar;
}

StatusBar::~StatusBar() {
  // Texts first, then the engine and fonts they use.
  TTF_DestroyText(detail_);
  TTF_DestroyText(status_);
  if (engine_ != nullptr) {
    TTF_DestroyRendererTextEngine(engine_);
  }
  TTF_CloseFont(detail_font_);
  TTF_CloseFont(status_font_);
  if (ttf_initialized_) {
    TTF_Quit();
  }
}

void StatusBar::SetStatus(const std::string& text) {
  TTF_SetTextString(status_, text.c_str(), text.size());
}

void StatusBar::SetDetail(const std::string& text) {
  TTF_SetTextString(detail_, text.c_str(), text.size());
}

void StatusBar::Draw(SDL_Renderer* renderer) const {
  SDL_BlendMode old_mode = SDL_BLENDMODE_NONE;
  SDL_GetRenderDrawBlendMode(renderer, &old_mode);
  SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
  SDL_SetRenderDrawColor(renderer, 0, 0, 0, 160);
  SDL_RenderFillRect(renderer, &kBar);
  SDL_SetRenderDrawBlendMode(renderer, old_mode);

  TTF_DrawRendererText(status_, kTextLeft, kStatusTop);
  TTF_DrawRendererText(detail_, kTextLeft, kDetailTop);
}
