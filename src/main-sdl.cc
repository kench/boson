#include "main-sdl.h"

#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#if __has_include(<SDL3/SDL_openxr.h>)
#include <SDL3/SDL_openxr.h>
#endif
#include <SDL3/SDL_main.h>

#include "alert-queue.h"
#include "options.h"
#include "overlay.h"
#include "settings.h"
#include "theme.h"
#ifdef _WIN32
#include "spout-sender.h"
#endif
#ifdef __APPLE__
#include "syphon-sender.h"
#endif
#include "twitch/auth-worker.h"
#include "twitch/eventsub-worker.h"
#include "twitch/eventsub.h"
#include "twitch/status.h"

namespace {

#if __has_include(<SDL3/SDL_openxr.h>)
constexpr bool kSdlHasOpenXrSupport = true;
#else
constexpr bool kSdlHasOpenXrSupport = false;
#endif

// Set with -DBOSON_TWITCH_CLIENT_ID=...; empty turns Twitch sign-in off.
constexpr char kTwitchClientId[] = BOSON_TWITCH_CLIENT_ID;
// Filled behind the overlay so OBS can key it out (Chroma Key filter,
// key colour green).
constexpr SDL_Color kBackgroundColor = {0, 255, 0, SDL_ALPHA_OPAQUE};
// The vertical overlay's frame, in pixels: a common vertical canvas size.
constexpr int kVerticalWidth = 1080;
constexpr int kVerticalHeight = 1920;
// Linux has no Spout or Syphon, so the vertical overlay gets a window of its
// own instead, over the key colour, for OBS's window capture. Its starting
// size on screen; it's resizable, and drawn at real pixels.
#if defined(_WIN32) || defined(__APPLE__)
constexpr bool kVerticalWindow = false;
#else
constexpr bool kVerticalWindow = true;
#endif
constexpr int kVerticalWindowWidth = 540;
constexpr int kVerticalWindowHeight = 960;
#if defined(_WIN32) || defined(__APPLE__)
// What Spout receivers (such as OBS's Spout2 plugin) and Syphon clients
// (such as OBS's Syphon Client source) list this app's outputs as.
constexpr char kSenderName[] = "Boson";
constexpr char kVerticalSenderName[] = "Boson Vertical";
#endif
// Keys: show a test alert, and show or hide the status bar.
constexpr SDL_Keycode kTestAlertKey = SDLK_T;
constexpr SDL_Keycode kToggleStatusKey = SDLK_H;

// Where SDL_GetPrefPath() puts per-user files.
constexpr char kPrefOrganization[] = "tv.kenley";
constexpr char kPrefApplication[] = "Boson";
constexpr char kTwitchTokenFile[] = "twitch-tokens.json";

// Everything the app keeps between SDL callbacks. Created in SDL_AppInit and
// handed back by SDL as `appstate`.
struct AppState {
  // We will use this renderer to draw into this window every frame.
  SDL_Window* window = nullptr;
  SDL_Renderer* renderer = nullptr;
  // May stay null if no GPU device is available.
  SDL_GPUDevice* gpu_device = nullptr;
  // These will be populated by SDL.
  XrInstance xr_instance = XR_NULL_HANDLE;
  XrSystemId xr_system_id = 0;
  // Quit after this many frames when non-zero (see kQuitAfterFramesEnv).
  std::uint64_t frame_limit = 0;
  std::uint64_t frame_count = 0;
  // The theme from the settings, or nothing for the built-in look.
  std::optional<Theme> theme;
  // Null if fonts couldn't be loaded; the app then only logs.
  std::unique_ptr<Overlay> overlay;
  AlertQueue alerts;
#ifdef _WIN32
  // Null if Spout couldn't start. Each frame's alert is drawn into
  // spout_frame (the window's size, transparent around the card) and sent.
  std::unique_ptr<SpoutSender> spout;
  SDL_Texture* spout_frame = nullptr;
#endif
  // The vertical overlay, if kVerticalEnv is set: each frame's alert is
  // drawn into vertical_frame (kVerticalWidth x kVerticalHeight).
  std::unique_ptr<Overlay> vertical_overlay;
  SDL_Texture* vertical_frame = nullptr;
#ifdef _WIN32
  // Sends vertical_frame; null if Spout couldn't start.
  std::unique_ptr<SpoutSender> vertical_spout;
#endif
#ifdef __APPLE__
  // Null if Syphon couldn't start. Each sender owns the frames it shares;
  // with vertical_syphon, the vertical overlay draws into those instead of
  // vertical_frame.
  std::unique_ptr<SyphonSender> syphon;
  std::unique_ptr<SyphonSender> vertical_syphon;
#endif
  // With kVerticalWindow, the vertical overlay's window, which it draws into
  // instead of vertical_frame. Null once closed.
  SDL_Window* vertical_window = nullptr;
  SDL_Renderer* vertical_renderer = nullptr;
  // Not owned: the texture the vertical overlay was last drawn into.
  SDL_Texture* vertical_drawn = nullptr;
  // Null when Twitch sign-in is off.
  std::unique_ptr<boson::twitch::AuthWorker> twitch_auth;
  // Uses twitch_auth, so it is declared after it and destroyed first.
  std::unique_ptr<boson::twitch::EventSubWorker> twitch_events;
};

SDL_PropertiesID GetGpuDeviceProperties([[maybe_unused]] AppState& state) {
  SDL_PropertiesID properties = SDL_CreateProperties();
#if __has_include(<SDL3/SDL_openxr.h>)
  SDL_SetBooleanProperty(properties,
                         SDL_PROP_GPU_DEVICE_CREATE_XR_ENABLE_BOOLEAN, true);
  SDL_SetPointerProperty(properties,
                         SDL_PROP_GPU_DEVICE_CREATE_XR_INSTANCE_POINTER,
                         &state.xr_instance);
  SDL_SetPointerProperty(properties,
                         SDL_PROP_GPU_DEVICE_CREATE_XR_SYSTEM_ID_POINTER,
                         &state.xr_system_id);
#endif
  return properties;
}

// Logs `text` and shows it on screen as the status line.
void ShowStatus(AppState& state, const std::string& text) {
  SDL_Log("%s", text.c_str());
  if (state.overlay != nullptr) {
    state.overlay->SetStatus(text);
  }
}

// The per-user folder for settings and tokens, or nothing (logged) if there
// isn't one.
std::optional<std::filesystem::path> PrefPath() {
  char* pref_path = SDL_GetPrefPath(kPrefOrganization, kPrefApplication);
  if (pref_path == nullptr) {
    SDL_Log("No folder for settings: %s", SDL_GetError());
    return std::nullopt;
  }
  std::filesystem::path path(pref_path);
  SDL_free(pref_path);
  return path;
}

// Reads the settings file, creating it if it's missing.
Settings LoadUserSettings() {
  const std::optional<std::filesystem::path> pref_path = PrefPath();
  if (!pref_path) {
    return {};
  }
  const std::filesystem::path path = *pref_path / kSettingsFile;
  const LoadedSettings loaded = LoadSettings(path);
  const std::string name = path.string();
  switch (loaded.source) {
    case SettingsSource::kFile:
      SDL_Log("Settings: read %s", name.c_str());
      break;
    case SettingsSource::kCreated:
      SDL_Log("Settings: created %s with the defaults", name.c_str());
      break;
    case SettingsSource::kDefaults:
      SDL_Log("Settings: couldn't read %s; using the defaults", name.c_str());
      break;
  }
  return loaded.settings;
}

// The theme to draw with: the folder in kThemeEnv, else the one the
// settings name. Nothing (logged) for the built-in look, which is also the
// fallback if the theme can't be read.
std::optional<Theme> LoadUserTheme(const Settings& settings) {
  std::filesystem::path folder;
  if (const char* env = std::getenv(kThemeEnv);
      env != nullptr && env[0] != '\0') {
    folder = env;
  } else if (settings.theme == kDefaultThemeName) {
    SDL_Log("Theme: the built-in look");
    return std::nullopt;
  } else {
    const std::optional<std::filesystem::path> pref_path = PrefPath();
    std::optional<std::filesystem::path> installed;
    if (pref_path) {
      installed = InstalledThemeFolder(*pref_path, settings.theme);
    }
    if (!installed) {
      SDL_Log("Theme: can't use \"%s\"; using the built-in look",
              settings.theme.c_str());
      return std::nullopt;
    }
    folder = *installed;
  }
  const std::string name = folder.string();
  ThemeParse parsed = LoadTheme(folder);
  for (const std::string& warning : parsed.warnings) {
    SDL_Log("Theme %s: %s", name.c_str(), warning.c_str());
  }
  if (!parsed.theme) {
    SDL_Log("Theme: %s; using the built-in look", parsed.error.c_str());
    return std::nullopt;
  }
  SDL_Log("Theme: \"%s\" from %s", parsed.theme->name.c_str(), name.c_str());
  return std::move(parsed.theme);
}

// An overlay in `theme` (nothing for the built-in look), landscape or
// portrait. If the theme's fonts can't be opened, falls back to the
// built-in look.
std::unique_ptr<Overlay> CreateOverlay(SDL_Renderer* renderer,
                                       const std::optional<Theme>& theme,
                                       bool portrait) {
  const auto create = [&](const Theme& with) {
    return Overlay::Create(renderer, portrait ? with.portrait : with.landscape,
                           with);
  };
  if (theme) {
    if (std::unique_ptr<Overlay> overlay = create(*theme)) {
      return overlay;
    }
    SDL_Log("Theme: couldn't draw with \"%s\"; using the built-in look",
            theme->name.c_str());
  }
  return create(Theme{});
}

void StartTwitchSignIn(AppState& state) {
  if (kTwitchClientId[0] == '\0') {
    ShowStatus(state,
               "Twitch sign-in is off: build with -DBOSON_TWITCH_CLIENT_ID");
    return;
  }
  if (std::getenv(kNoTwitchEnv) != nullptr) {
    ShowStatus(state, std::string("Twitch sign-in is off: ") + kNoTwitchEnv +
                          " is set");
    return;
  }
  const std::optional<std::filesystem::path> pref_path = PrefPath();
  if (!pref_path) {
    ShowStatus(state, "Twitch sign-in is off: no folder for settings");
    return;
  }
  ShowStatus(state, "Signing in to Twitch...");
  const std::filesystem::path token_path = *pref_path / kTwitchTokenFile;
  state.twitch_auth = std::make_unique<boson::twitch::AuthWorker>(
      boson::twitch::Authenticator::Options{kTwitchClientId,
                                            boson::twitch::kChannelScopes},
      token_path);
  // Connects once sign-in has credentials.
  state.twitch_events = std::make_unique<boson::twitch::EventSubWorker>(
      kTwitchClientId,
      [auth = state.twitch_auth.get()] { return auth->credentials(); });
}

// Draws `alert` with `overlay` into `target`, a render target, clearing it to
// transparent first.
void DrawAlertInto(SDL_Renderer* renderer, Overlay& overlay, const Alert* alert,
                   SDL_Texture* target) {
  SDL_SetRenderTarget(renderer, target);
  SDL_SetRenderDrawColor(renderer, 0, 0, 0, SDL_ALPHA_TRANSPARENT);
  SDL_RenderClear(renderer);
  overlay.DrawAlert(renderer, alert);
  // Also hands the drawing to the GPU (SDL's Metal renderer commits here).
  SDL_SetRenderTarget(renderer, nullptr);
}

// Draws `alert` with `overlay` into `*frame`, a `width` x `height` render
// target that's transparent around the card, (re)creating it at that size
// first. Returns false if the texture couldn't be made.
bool DrawAlertFrame(SDL_Renderer* renderer, Overlay& overlay,
                    const Alert* alert, int width, int height,
                    SDL_Texture** frame) {
  if (*frame == nullptr || (*frame)->w != width || (*frame)->h != height) {
    SDL_DestroyTexture(*frame);
    *frame = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                               SDL_TEXTUREACCESS_TARGET, width, height);
    if (*frame == nullptr) {
      SDL_Log("Couldn't create a %dx%d frame: %s", width, height,
              SDL_GetError());
      return false;
    }
    SDL_SetTextureBlendMode(*frame, SDL_BLENDMODE_BLEND);
  }
  DrawAlertInto(renderer, overlay, alert, *frame);
  return true;
}

// Fills the current render target with the key colour.
void ClearToKeyColor(SDL_Renderer* renderer) {
  SDL_SetRenderDrawColor(renderer, kBackgroundColor.r, kBackgroundColor.g,
                         kBackgroundColor.b, kBackgroundColor.a);
  SDL_RenderClear(renderer);
}

#ifdef __APPLE__
// Draws `alert` with `overlay` into the next frame of `syphon` and publishes.
// Returns the texture drawn into, or null if there was none.
SDL_Texture* SendSyphonFrame(SDL_Renderer* renderer, SyphonSender& syphon,
                             Overlay& overlay, const Alert* alert, int width,
                             int height) {
  SDL_Texture* frame = syphon.NextFrame(width, height);
  if (frame == nullptr) {
    return nullptr;
  }
  DrawAlertInto(renderer, overlay, alert, frame);
  syphon.Send();
  return frame;
}

// Shares the main overlay's alert over Syphon, at the window's size.
void SendMainSyphonFrame(AppState& state, const Alert* alert) {
  int width = 0;
  int height = 0;
  if (state.syphon == nullptr || state.overlay == nullptr ||
      !SDL_GetCurrentRenderOutputSize(state.renderer, &width, &height)) {
    return;
  }
  SendSyphonFrame(state.renderer, *state.syphon, *state.overlay, alert, width,
                  height);
}
#endif

#ifdef _WIN32
// Draws `alert` into state.spout_frame at the window's size and sends it
// over Spout. Returns the frame, or null if that failed.
SDL_Texture* SendSpoutFrame(AppState& state, const Alert* alert) {
  int width = 0;
  int height = 0;
  if (!SDL_GetCurrentRenderOutputSize(state.renderer, &width, &height) ||
      !DrawAlertFrame(state.renderer, *state.overlay, alert, width, height,
                      &state.spout_frame)) {
    return nullptr;
  }
  state.spout->Send(state.spout_frame);
  return state.spout_frame;
}
#endif

// Draws `alert` into the vertical frame, and sends it over Spout on Windows
// and Syphon on macOS; on Linux, draws it in the vertical window.
void DrawVerticalFrame(AppState& state, const Alert* alert) {
  if (state.vertical_renderer != nullptr) {
    ClearToKeyColor(state.vertical_renderer);
    if (state.vertical_overlay != nullptr) {
      state.vertical_overlay->DrawAlert(state.vertical_renderer, alert);
    }
    return;
  }
  if (state.vertical_overlay == nullptr) {
    return;
  }
#ifdef __APPLE__
  if (state.vertical_syphon != nullptr) {
    state.vertical_drawn = SendSyphonFrame(
        state.renderer, *state.vertical_syphon, *state.vertical_overlay, alert,
        kVerticalWidth, kVerticalHeight);
    return;
  }
#endif
  if (!DrawAlertFrame(state.renderer, *state.vertical_overlay, alert,
                      kVerticalWidth, kVerticalHeight, &state.vertical_frame)) {
    return;
  }
  state.vertical_drawn = state.vertical_frame;
#ifdef _WIN32
  if (state.vertical_spout != nullptr) {
    state.vertical_spout->Send(state.vertical_frame);
  }
#endif
}

// Draws the window: the alert and status bar over the key colour.
void DrawFrame(AppState& state, const Alert* alert) {
  ClearToKeyColor(state.renderer);
  if (state.overlay == nullptr) {
    return;
  }
#ifdef _WIN32
  // With Spout, the window shows the frame that was sent, so both match.
  if (state.spout != nullptr) {
    if (SDL_Texture* frame = SendSpoutFrame(state, alert)) {
      SDL_RenderTexture(state.renderer, frame, nullptr, nullptr);
      state.overlay->DrawStatusBar(state.renderer);
      return;
    }
  }
#endif
  state.overlay->Draw(state.renderer, alert);
}

// Saves what has been drawn this frame into `target` (null for the window)
// as a BMP, if the environment variable `path_env` names a file.
void SaveScreenshot(SDL_Renderer* renderer, SDL_Texture* target,
                    const char* path_env) {
  const char* path = std::getenv(path_env);
  if (path == nullptr || path[0] == '\0') {
    return;
  }
  SDL_SetRenderTarget(renderer, target);
  SDL_Surface* surface = SDL_RenderReadPixels(renderer, nullptr);
  SDL_SetRenderTarget(renderer, nullptr);
  if (surface == nullptr || !SDL_SaveBMP(surface, path)) {
    SDL_Log("Couldn't save the screenshot: %s", SDL_GetError());
  } else {
    SDL_Log("Saved the screenshot to %s", path);
  }
  SDL_DestroySurface(surface);
}

// Starts the vertical overlay: in its own window on Linux, otherwise off
// screen and shared over Spout or Syphon.
void StartVertical(AppState& state) {
  if constexpr (kVerticalWindow) {
    if (!SDL_CreateWindowAndRenderer(
            "Boson Vertical", kVerticalWindowWidth, kVerticalWindowHeight,
            SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY,
            &state.vertical_window, &state.vertical_renderer)) {
      SDL_Log("Couldn't create the vertical window: %s", SDL_GetError());
      return;
    }
    // No vsync: presenting the main window already paces each frame.
    state.vertical_overlay =
        CreateOverlay(state.vertical_renderer, state.theme, /*portrait=*/true);
    return;
  }
  state.vertical_overlay =
      CreateOverlay(state.renderer, state.theme, /*portrait=*/true);
  if (state.vertical_overlay == nullptr) {
    return;
  }
#ifdef _WIN32
  state.vertical_spout =
      SpoutSender::Create(state.renderer, kVerticalSenderName);
#endif
#ifdef __APPLE__
  state.vertical_syphon =
      SyphonSender::Create(state.renderer, kVerticalSenderName);
#endif
}

// Closes the vertical window, if `window_id` is it; the main window stays.
// Returns whether it was.
bool CloseVerticalWindow(AppState& state, SDL_WindowID window_id) {
  if (state.vertical_window == nullptr ||
      window_id != SDL_GetWindowID(state.vertical_window)) {
    return false;
  }
  // Its textures belong to the renderer, so the overlay goes first.
  state.vertical_overlay.reset();
  SDL_DestroyRenderer(state.vertical_renderer);
  SDL_DestroyWindow(state.vertical_window);
  state.vertical_renderer = nullptr;
  state.vertical_window = nullptr;
  SDL_Log("Closed the vertical window; it opens again at the next start");
  return true;
}

void HandleTwitchEvents(AppState& state) {
  if (state.twitch_auth == nullptr) {
    return;
  }
  for (const boson::twitch::EventSubEvent& event :
       state.twitch_events->TakeEvents()) {
    SDL_Log("Twitch EventSub: %s", event.text.c_str());
    if (state.overlay != nullptr) {
      state.overlay->SetDetail(event.text);
    }
    if (event.alert) {
      state.alerts.Push(*event.alert);
    }
  }
  using Type = boson::twitch::AuthEvent::Type;
  for (const boson::twitch::AuthEvent& event :
       state.twitch_auth->TakeEvents()) {
    ShowStatus(state, boson::twitch::DescribeAuthEvent(event));
    if (event.type == Type::kSignInRequired &&
        !SDL_OpenURL(event.verification_uri.c_str())) {
      SDL_Log("Couldn't open the browser: %s", SDL_GetError());
    }
  }
}

Alert TestAlert() {
  return {"Test alert: Boson followed!",
          "Press T for another, H to show or hide the status bar"};
}

}  // namespace

// SDL's main callbacks. SDL defines these names, so they don't follow the
// project's naming rules.

// Runs once at startup.
SDL_AppResult SDL_AppInit(void** appstate, int /*argc*/, char* /*argv*/[]) {
  SDL_SetAppMetadata("Boson", BOSON_VERSION, BOSON_APP_ID);

  auto* state = new AppState();
  *appstate = state;

  state->frame_limit = ParseFrameLimit(std::getenv(kQuitAfterFramesEnv));
  if (state->frame_limit != 0) {
    SDL_Log("Quitting after %llu frames",
            static_cast<unsigned long long>(state->frame_limit));
  }

  if (!SDL_Init(SDL_INIT_VIDEO)) {
    SDL_Log("Couldn't initialize SDL: %s", SDL_GetError());
    return SDL_APP_FAILURE;
  }
  const Settings settings = LoadUserSettings();

  SDL_PropertiesID gpu_device_properties = GetGpuDeviceProperties(*state);
  state->gpu_device = SDL_CreateGPUDeviceWithProperties(gpu_device_properties);
  if (state->gpu_device == nullptr) {
    SDL_Log("Failed to create GPU device: %s", SDL_GetError());
  }
  SDL_DestroyProperties(gpu_device_properties);

  if (!kSdlHasOpenXrSupport) {
    SDL_Log("SDL3 library does not have OpenXR support");
  } else if (state->xr_instance == XR_NULL_HANDLE) {
    SDL_Log("XR instance unavailable");
  } else {
    SDL_Log("XR instance initialized");
  }

  // The window is drawn with SDL's renderer, which picks its own backend, so
  // it doesn't ask for SDL_WINDOW_METAL or SDL_WINDOW_VULKAN. Add those once
  // the GPU device draws to the window.
  // High pixel density makes the renderer's output real pixels on Retina
  // and scaled Windows displays; the overlay lays itself out for that size.
#ifdef _WIN32
  // Spout shares Direct3D 11 textures.
  SDL_SetHint(SDL_HINT_RENDER_DRIVER, SpoutSender::kRenderDrivers);
#endif
#ifdef __APPLE__
  // Syphon shares Metal textures.
  SDL_SetHint(SDL_HINT_RENDER_DRIVER, SyphonSender::kRenderDrivers);
#endif
  if (!SDL_CreateWindowAndRenderer(
          "Boson", 1280, 720,
          SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY, &state->window,
          &state->renderer)) {
    SDL_Log("Couldn't create window/renderer: %s", SDL_GetError());
    return SDL_APP_FAILURE;
  }
  // Paced by the display: an overlay has no use for more frames, and the
  // Syphon sender relies on it (see SyphonSender::Send).
  if (!SDL_SetRenderVSync(state->renderer, 1)) {
    SDL_Log("Couldn't turn on vsync: %s", SDL_GetError());
  }
  state->theme = LoadUserTheme(settings);
  state->overlay =
      CreateOverlay(state->renderer, state->theme, /*portrait=*/false);
#ifdef _WIN32
  if (state->overlay != nullptr) {
    state->spout = SpoutSender::Create(state->renderer, kSenderName);
  }
#endif
#ifdef __APPLE__
  if (state->overlay != nullptr) {
    state->syphon = SyphonSender::Create(state->renderer, kSenderName);
  }
#endif
  if (settings.vertical || std::getenv(kVerticalEnv) != nullptr) {
    StartVertical(*state);
  }
  if (std::getenv(kTestAlertEnv) != nullptr) {
    state->alerts.Push(TestAlert());
  }

  StartTwitchSignIn(*state);
  return SDL_APP_CONTINUE;
}

// Runs when a new event (mouse input, keypresses, etc.) occurs.
SDL_AppResult SDL_AppEvent(void* appstate, SDL_Event* event) {
  if (event->type != SDL_EVENT_MOUSE_MOTION) {
    SDL_Log("Event received: %d", static_cast<int>(event->type));
  }
  if (event->type == SDL_EVENT_QUIT) {
    return SDL_APP_SUCCESS;
  }
  AppState& state = *static_cast<AppState*>(appstate);
  // With two windows, SDL only sends SDL_EVENT_QUIT once both are closed, so
  // closing the main one quits here.
  if (event->type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
      !CloseVerticalWindow(state, event->window.windowID)) {
    return SDL_APP_SUCCESS;
  }
  if (event->type == SDL_EVENT_KEY_DOWN && !event->key.repeat) {
    if (event->key.key == kTestAlertKey) {
      state.alerts.Push(TestAlert());
    } else if (event->key.key == kToggleStatusKey && state.overlay != nullptr) {
      state.overlay->set_status_visible(!state.overlay->status_visible());
    }
  }
  return SDL_APP_CONTINUE;
}

// Runs once per frame, and is the heart of the program.
SDL_AppResult SDL_AppIterate(void* appstate) {
  AppState& state = *static_cast<AppState*>(appstate);
  HandleTwitchEvents(state);

  const Alert* alert = state.alerts.Update(AlertQueue::Clock::now());
  // Off screen first: drawing them changes the render target.
  DrawVerticalFrame(state, alert);
#ifdef __APPLE__
  SendMainSyphonFrame(state, alert);
#endif
  DrawFrame(state, alert);
  const bool last_frame =
      state.frame_limit != 0 && ++state.frame_count >= state.frame_limit;
  if (last_frame) {
    SaveScreenshot(state.renderer, nullptr, kScreenshotEnv);
    if (state.vertical_renderer != nullptr) {
      SaveScreenshot(state.vertical_renderer, nullptr, kVerticalScreenshotEnv);
    } else if (state.vertical_drawn != nullptr) {
      SaveScreenshot(state.renderer, state.vertical_drawn,
                     kVerticalScreenshotEnv);
    }
  }
  if (state.vertical_renderer != nullptr) {
    SDL_RenderPresent(state.vertical_renderer);
  }
  SDL_RenderPresent(state.renderer);

  if (last_frame) {
    return SDL_APP_SUCCESS;
  }
  return SDL_APP_CONTINUE;
}

// Runs once at shutdown, also after SDL_AppInit fails.
void SDL_AppQuit(void* appstate, SDL_AppResult /*result*/) {
  auto* state = static_cast<AppState*>(appstate);
  if (state == nullptr) {
    return;
  }
#ifdef _WIN32
  // Before SDL destroys the renderer, whose device Spout shares.
  state->vertical_spout.reset();
  state->spout.reset();
#endif
#ifdef __APPLE__
  // Before SDL destroys the renderer, which owns their frames' textures.
  state->vertical_syphon.reset();
  state->syphon.reset();
#endif
  // Stops the Twitch threads; may wait for one HTTP request to finish.
  state->twitch_events.reset();
  state->twitch_auth.reset();
  if (state->gpu_device != nullptr) {
    SDL_DestroyGPUDevice(state->gpu_device);
  }
  // SDL cleans up the window and renderer.
  delete state;
}

int SDLCALL AppMain(int argc, char* argv[]) {
  SDL_Log("Hello, SDL!");
  return SDL_EnterAppMainCallbacks(argc, argv, SDL_AppInit, SDL_AppIterate,
                                   SDL_AppEvent, SDL_AppQuit);
}
