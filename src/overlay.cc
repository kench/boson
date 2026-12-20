#include "overlay.h"

#include <filesystem>
#include <string>
#include <system_error>

#include "resources.h"

namespace {

// The file of `font`: found among the app's resources if it's bundled.
std::optional<std::filesystem::path> FontPath(const ThemeFont& font) {
  if (!font.bundled) {
    return font.path;
  }
  const char* base_path = SDL_GetBasePath();
  if (base_path == nullptr) {
    SDL_Log("Couldn't find the app's folder: %s", SDL_GetError());
    return std::nullopt;
  }
  std::optional<std::filesystem::path> path =
      FindResource(base_path, font.path);
  if (!path) {
    SDL_Log("Couldn't find %s next to the app", font.path.string().c_str());
  }
  return path;
}

TTF_Font* OpenFont(const ThemeFont& theme_font, float size) {
  const std::optional<std::filesystem::path> path = FontPath(theme_font);
  if (!path) {
    return nullptr;
  }
  TTF_Font* font = TTF_OpenFont(path->string().c_str(), size);
  if (font == nullptr) {
    SDL_Log("Couldn't open %s: %s", path->string().c_str(), SDL_GetError());
  }
  return font;
}

// `image` as a texture, or null after logging why it can't be drawn.
SDL_Texture* LoadImage(SDL_Renderer* renderer, const ThemeImage& image) {
  const std::string path = image.path.string();
  std::error_code error;
  const std::uintmax_t bytes = std::filesystem::file_size(image.path, error);
  if (error) {
    SDL_Log("Couldn't read %s: %s", path.c_str(), error.message().c_str());
    return nullptr;
  }
  if (bytes > kMaxThemeImageBytes) {
    SDL_Log("Not drawing %s: it's over %d MiB", path.c_str(),
            kMaxThemeImageMebibytes);
    return nullptr;
  }
  // SDL's PNG loader is for trusted files only, which themes are.
  SDL_Surface* surface = SDL_LoadPNG(path.c_str());
  if (surface == nullptr) {
    SDL_Log("Couldn't load %s: %s", path.c_str(), SDL_GetError());
    return nullptr;
  }
  SDL_Texture* texture = nullptr;
  const std::optional<std::string> problem =
      ThemeImageProblem(image, surface->w, surface->h);
  if (problem) {
    SDL_Log("Not drawing %s: %s", path.c_str(), problem->c_str());
  } else {
    texture = SDL_CreateTextureFromSurface(renderer, surface);
    if (texture == nullptr) {
      SDL_Log("Couldn't use %s: %s", path.c_str(), SDL_GetError());
    }
  }
  SDL_DestroySurface(surface);
  return texture;
}

void FillRect(SDL_Renderer* renderer, const SDL_FRect& rect, ThemeColor color) {
  SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
  SDL_RenderFillRect(renderer, &rect);
}

int TextWidth(TTF_Text* text) {
  int width = 0;
  TTF_GetTextSize(text, &width, nullptr);
  return width;
}

int TextHeight(TTF_Text* text) {
  int height = 0;
  TTF_GetTextSize(text, nullptr, &height);
  return height;
}

}  // namespace

void Overlay::Image::Load(SDL_Renderer* renderer,
                          const std::optional<ThemeImage>& theme_image) {
  if (theme_image) {
    image = *theme_image;
    texture = LoadImage(renderer, image);
  }
}

void Overlay::Image::Draw(SDL_Renderer* renderer, const ScreenLayout& layout,
                          const SDL_FRect& rect) const {
  SDL_RenderTexture9Grid(renderer, texture, nullptr, image.left, image.right,
                         image.top, image.bottom, image.scale * layout.scale,
                         &rect);
}

std::unique_ptr<Overlay> Overlay::Create(SDL_Renderer* renderer,
                                         const OverlayLayout& design,
                                         const Theme& theme) {
  std::unique_ptr<Overlay> overlay(new Overlay(design, theme));
  if (!overlay->Load()) {
    return nullptr;
  }
  overlay->engine_ = TTF_CreateRendererTextEngine(renderer);
  if (overlay->engine_ == nullptr) {
    SDL_Log("Couldn't create the text engine: %s", SDL_GetError());
    return nullptr;
  }
  overlay->status_ =
      TTF_CreateText(overlay->engine_, overlay->status_font_.font, "", 0);
  overlay->detail_ =
      TTF_CreateText(overlay->engine_, overlay->detail_font_.font, "", 0);
  overlay->title_ =
      TTF_CreateText(overlay->engine_, overlay->title_font_.font, "", 0);
  overlay->message_ =
      TTF_CreateText(overlay->engine_, overlay->message_font_.font, "", 0);
  if (overlay->status_ == nullptr || overlay->detail_ == nullptr ||
      overlay->title_ == nullptr || overlay->message_ == nullptr) {
    SDL_Log("Couldn't create text: %s", SDL_GetError());
    return nullptr;
  }
  const auto set_color = [](TTF_Text* text, ThemeColor color) {
    TTF_SetTextColor(text, color.r, color.g, color.b, color.a);
  };
  set_color(overlay->status_, theme.status_color);
  set_color(overlay->detail_, theme.detail_color);
  set_color(overlay->title_, theme.title_color);
  set_color(overlay->message_, theme.message_color);
  // An image that can't be loaded leaves its colours in its place.
  overlay->card_image_.Load(renderer, theme.card_image);
  overlay->status_bar_image_.Load(renderer, theme.status_bar_image);
  return overlay;
}

bool Overlay::Load() {
  if (!TTF_Init()) {
    SDL_Log("Couldn't initialize SDL_ttf: %s", SDL_GetError());
    return false;
  }
  ttf_initialized_ = true;
  status_font_ = {OpenFont(theme_.status_font, design_.status_size),
                  design_.status_size};
  detail_font_ = {OpenFont(theme_.detail_font, design_.detail_size),
                  design_.detail_size};
  title_font_ = {OpenFont(theme_.title_font, design_.title_size),
                 design_.title_size};
  message_font_ = {OpenFont(theme_.message_font, design_.message_size),
                   design_.message_size};
  if (status_font_.font == nullptr || detail_font_.font == nullptr ||
      title_font_.font == nullptr || message_font_.font == nullptr) {
    return false;
  }
  // Wrapped alert lines are centred in their block.
  TTF_SetFontWrapAlignment(title_font_.font, TTF_HORIZONTAL_ALIGN_CENTER);
  TTF_SetFontWrapAlignment(message_font_.font, TTF_HORIZONTAL_ALIGN_CENTER);
  return true;
}

Overlay::~Overlay() {
  SDL_DestroyTexture(status_bar_image_.texture);
  SDL_DestroyTexture(card_image_.texture);
  // Texts first, then the engine and fonts they use.
  TTF_DestroyText(message_);
  TTF_DestroyText(title_);
  TTF_DestroyText(detail_);
  TTF_DestroyText(status_);
  if (engine_ != nullptr) {
    TTF_DestroyRendererTextEngine(engine_);
  }
  for (Font* font :
       {&message_font_, &title_font_, &detail_font_, &status_font_}) {
    TTF_CloseFont(font->font);
  }
  if (ttf_initialized_) {
    TTF_Quit();
  }
}

void Overlay::SetStatus(const std::string& text) {
  TTF_SetTextString(status_, text.c_str(), text.size());
}

void Overlay::SetDetail(const std::string& text) {
  TTF_SetTextString(detail_, text.c_str(), text.size());
}

void Overlay::Draw(SDL_Renderer* renderer, const Alert* alert) {
  DrawAlert(renderer, alert);
  DrawStatusBar(renderer);
}

void Overlay::DrawAlert(SDL_Renderer* renderer, const Alert* alert) {
  const std::optional<ScreenLayout> layout = Layout(renderer);
  if (!layout || alert == nullptr) {
    return;
  }
  if (shown_alert_ != *alert) {
    ShowAlert(*alert);
  }
  DrawCard(renderer, *layout, *alert);
}

void Overlay::DrawStatusBar(SDL_Renderer* renderer) {
  const std::optional<ScreenLayout> layout = Layout(renderer);
  if (layout && status_visible_) {
    DrawBar(renderer, *layout);
  }
}

std::optional<ScreenLayout> Overlay::Layout(SDL_Renderer* renderer) {
  int width = 0;
  int height = 0;
  if (!SDL_GetCurrentRenderOutputSize(renderer, &width, &height)) {
    return std::nullopt;
  }
  const ScreenLayout layout = ScreenLayout::Fit(
      width, height, design_.canvas_width, design_.canvas_height);
  if (layout.scale != scale_) {
    Rescale(layout);
  }
  return layout;
}

void Overlay::Rescale(const ScreenLayout& layout) {
  scale_ = layout.scale;
  for (const Font* font :
       {&status_font_, &detail_font_, &title_font_, &message_font_}) {
    TTF_SetFontSize(font->font, font->base_size * scale_);
  }
  const int wrap = static_cast<int>(layout.Size(design_.card_width -
                                                2 * design_.card_padding -
                                                design_.card_accent_width));
  TTF_SetTextWrapWidth(title_, wrap);
  TTF_SetTextWrapWidth(message_, wrap);
}

void Overlay::ShowAlert(const Alert& alert) {
  shown_alert_ = alert;
  TTF_SetTextString(title_, alert.title.c_str(), alert.title.size());
  TTF_SetTextString(message_, alert.message.c_str(), alert.message.size());
}

void Overlay::DrawCard(SDL_Renderer* renderer, const ScreenLayout& layout,
                       const Alert& alert) const {
  const bool has_message = !alert.message.empty();
  const float padding = layout.Size(design_.card_padding);
  const auto title_height = static_cast<float>(TextHeight(title_));
  const float message_height =
      has_message ? layout.Size(design_.title_message_gap) +
                        static_cast<float>(TextHeight(message_))
                  : 0;
  const float accent = layout.Size(design_.card_accent_width);
  SDL_FRect card = {layout.X((design_.canvas_width - design_.card_width) / 2),
                    layout.Y(design_.card_top), layout.Size(design_.card_width),
                    padding * 2 + title_height + message_height};
  if (card_image_.texture != nullptr) {
    card_image_.Draw(renderer, layout, card);
  } else {
    FillRect(renderer, card, theme_.card_color);
    FillRect(renderer, {card.x, card.y, accent, card.h}, theme_.accent_color);
  }

  // Centre each line in the card, to the right of the accent stripe.
  const float inner_left = card.x + accent;
  const float inner_width = card.w - accent;
  const auto centred = [&](TTF_Text* text) {
    return inner_left + (inner_width - static_cast<float>(TextWidth(text))) / 2;
  };
  TTF_DrawRendererText(title_, centred(title_), card.y + padding);
  if (has_message) {
    TTF_DrawRendererText(message_, centred(message_),
                         card.y + padding + title_height +
                             layout.Size(design_.title_message_gap));
  }
}

void Overlay::DrawBar(SDL_Renderer* renderer,
                      const ScreenLayout& layout) const {
  const float bar_top = design_.canvas_height - design_.status_bar_height;
  const SDL_FRect bar = {layout.X(0), layout.Y(bar_top),
                         layout.Size(design_.canvas_width),
                         layout.Size(design_.status_bar_height)};
  if (status_bar_image_.texture != nullptr) {
    // Textures blend by default.
    status_bar_image_.Draw(renderer, layout, bar);
  } else {
    SDL_BlendMode old_mode = SDL_BLENDMODE_NONE;
    SDL_GetRenderDrawBlendMode(renderer, &old_mode);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    FillRect(renderer, bar, theme_.status_bar_color);
    SDL_SetRenderDrawBlendMode(renderer, old_mode);
  }

  TTF_DrawRendererText(status_, layout.X(design_.status_left),
                       layout.Y(bar_top + design_.status_top));
  TTF_DrawRendererText(detail_, layout.X(design_.status_left),
                       layout.Y(bar_top + design_.detail_top));
}
