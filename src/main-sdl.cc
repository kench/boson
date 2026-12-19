#include "main-sdl.h"

#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>
#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#if __has_include(<SDL3/SDL_openxr.h>)
#include <SDL3/SDL_openxr.h>
#endif
#include <SDL3/SDL_main.h>

#include "options.h"
#include "twitch/auth-worker.h"
#include "twitch/eventsub-worker.h"

namespace {

#if __has_include(<SDL3/SDL_openxr.h>)
constexpr bool kSdlHasOpenXrSupport = true;
#else
constexpr bool kSdlHasOpenXrSupport = false;
#endif

// Set with -DBOSON_TWITCH_CLIENT_ID=...; empty turns Twitch sign-in off.
constexpr char kTwitchClientId[] = BOSON_TWITCH_CLIENT_ID;
// OAuth scopes to request. stream.online and channel.update need none.
constexpr char kTwitchScopes[] = "";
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
  // Null when Twitch sign-in is off.
  std::unique_ptr<boson::twitch::AuthWorker> twitch_auth;
  // Uses twitch_auth, so it is declared after it and destroyed first.
  std::unique_ptr<boson::twitch::EventSubWorker> twitch_events;
};

SDL_PropertiesID GetGpuDeviceProperties(AppState& state) {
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

void StartTwitchSignIn(AppState& state) {
  if (kTwitchClientId[0] == '\0') {
    SDL_Log("Twitch sign-in is off: build with -DBOSON_TWITCH_CLIENT_ID=...");
    return;
  }
  char* pref_path = SDL_GetPrefPath(kPrefOrganization, kPrefApplication);
  if (pref_path == nullptr) {
    SDL_Log("Twitch sign-in is off: no folder for settings: %s",
            SDL_GetError());
    return;
  }
  const std::filesystem::path token_path =
      std::filesystem::path(pref_path) / kTwitchTokenFile;
  SDL_free(pref_path);
  state.twitch_auth = std::make_unique<boson::twitch::AuthWorker>(
      boson::twitch::Authenticator::Options{kTwitchClientId, kTwitchScopes},
      token_path);
  // Connects once sign-in has credentials.
  state.twitch_events = std::make_unique<boson::twitch::EventSubWorker>(
      kTwitchClientId,
      [auth = state.twitch_auth.get()] { return auth->credentials(); });
}

void HandleTwitchEvents(AppState& state) {
  if (state.twitch_auth == nullptr) {
    return;
  }
  for (const boson::twitch::EventSubEvent& event :
       state.twitch_events->TakeEvents()) {
    SDL_Log("Twitch EventSub: %s", event.text.c_str());
  }
  using Type = boson::twitch::AuthEvent::Type;
  for (const boson::twitch::AuthEvent& event :
       state.twitch_auth->TakeEvents()) {
    switch (event.type) {
      case Type::kSignInRequired:
        SDL_Log("Sign in to Twitch: open %s and check the code is %s",
                event.verification_uri.c_str(), event.user_code.c_str());
        if (!SDL_OpenURL(event.verification_uri.c_str())) {
          SDL_Log("Couldn't open the browser: %s", SDL_GetError());
        }
        break;
      case Type::kSignedIn:
        SDL_Log("Signed in to Twitch as %s (user ID %s)", event.login.c_str(),
                event.user_id.c_str());
        break;
      case Type::kFailed:
        SDL_Log("Twitch: %s", event.message.c_str());
        break;
    }
  }
}

}  // namespace

// SDL's main callbacks. SDL defines these names, so they don't follow the
// project's naming rules.

// Runs once at startup.
SDL_AppResult SDL_AppInit(void** appstate, int argc, char* argv[]) {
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
  if (!SDL_CreateWindowAndRenderer("Boson", 1280, 720, SDL_WINDOW_RESIZABLE,
                                   &state->window, &state->renderer)) {
    SDL_Log("Couldn't create window/renderer: %s", SDL_GetError());
    return SDL_APP_FAILURE;
  }
  SDL_SetRenderLogicalPresentation(state->renderer, 1280, 720,
                                   SDL_LOGICAL_PRESENTATION_LETTERBOX);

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
  return SDL_APP_CONTINUE;
}

// Runs once per frame, and is the heart of the program.
SDL_AppResult SDL_AppIterate(void* appstate) {
  AppState& state = *static_cast<AppState*>(appstate);
  HandleTwitchEvents(state);

  // Milliseconds to seconds.
  const double now = static_cast<double>(SDL_GetTicks()) / 1000.0;
  // Choose the color for this frame. The sine wave trick makes it fade
  // between colors smoothly.
  const float red = static_cast<float>(0.5 + 0.5 * SDL_sin(now));
  const float green =
      static_cast<float>(0.5 + 0.5 * SDL_sin(now + SDL_PI_D * 2 / 3));
  const float blue =
      static_cast<float>(0.5 + 0.5 * SDL_sin(now + SDL_PI_D * 4 / 3));
  SDL_SetRenderDrawColorFloat(state.renderer, red, green, blue,
                              SDL_ALPHA_OPAQUE_FLOAT);

  // Clear the window to the draw color and put it on the screen.
  SDL_RenderClear(state.renderer);
  SDL_RenderPresent(state.renderer);

  if (state.frame_limit != 0 && ++state.frame_count >= state.frame_limit) {
    return SDL_APP_SUCCESS;
  }
  return SDL_APP_CONTINUE;
}

// Runs once at shutdown, also after SDL_AppInit fails.
void SDL_AppQuit(void* appstate, SDL_AppResult result) {
  auto* state = static_cast<AppState*>(appstate);
  if (state == nullptr) {
    return;
  }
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
