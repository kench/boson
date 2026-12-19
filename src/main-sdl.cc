#include "main-sdl.h"

#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#if __has_include(<SDL3/SDL_openxr.h>)
#include <SDL3/SDL_openxr.h>
#endif
#include <SDL3/SDL_main.h>

#include "options.h"

namespace {

#if __has_include(<SDL3/SDL_openxr.h>)
constexpr bool kSdlHasOpenXrSupport = true;
#else
constexpr bool kSdlHasOpenXrSupport = false;
#endif
constexpr char kDummySdlVideoDriver[] = "dummy";

// We will use this renderer to draw into this window every frame.
SDL_Window* window = nullptr;
SDL_Renderer* renderer = nullptr;
// Quit after this many frames when non-zero (see kQuitAfterFramesEnv).
std::uint64_t frame_limit = 0;
std::uint64_t frame_count = 0;
// These will be populated by SDL.
XrInstance xr_instance = XR_NULL_HANDLE;
[[maybe_unused]] XrSystemId xr_system_id = 0;  // Unused without SDL OpenXR.

SDL_PropertiesID GetGpuDeviceProperties() {
  SDL_PropertiesID properties = SDL_CreateProperties();
#if __has_include(<SDL3/SDL_openxr.h>)
  SDL_SetBooleanProperty(properties,
                         SDL_PROP_GPU_DEVICE_CREATE_XR_ENABLE_BOOLEAN, true);
  SDL_SetPointerProperty(
      properties, SDL_PROP_GPU_DEVICE_CREATE_XR_INSTANCE_POINTER, &xr_instance);
  SDL_SetPointerProperty(properties,
                         SDL_PROP_GPU_DEVICE_CREATE_XR_SYSTEM_ID_POINTER,
                         &xr_system_id);
#endif
  return properties;
}

SDL_WindowFlags GetSdlWindowFlags() {
  const char* env_sdl_video_driver = std::getenv("SDL_VIDEO_DRIVER");
  if (env_sdl_video_driver == nullptr) {
    return SDL_WINDOW_RESIZABLE;
  } else if (std::strcmp(env_sdl_video_driver, kDummySdlVideoDriver)) {
#if defined(__APPLE__)
    return SDL_WINDOW_METAL;
#elif defined(_WIN32)
    return SDL_WINDOW_RESIZABLE;
#else
    return SDL_WINDOW_VULKAN;
#endif
  } else {
    // Disable hardware acceleration when dummy video driver is used.
    return SDL_WINDOW_RESIZABLE;
  }
}

}  // namespace

// SDL's main callbacks. SDL defines these names, so they don't follow the
// project's naming rules.

// Runs once at startup.
SDL_AppResult SDL_AppInit(void** appstate, int argc, char* argv[]) {
  SDL_SetAppMetadata("Boson", "1.0", "tv.kenley.boson.Boson");

  frame_limit = ParseFrameLimit(std::getenv(kQuitAfterFramesEnv));
  if (frame_limit != 0) {
    SDL_Log("Quitting after %llu frames",
            static_cast<unsigned long long>(frame_limit));
  }

  if (!SDL_Init(SDL_INIT_VIDEO)) {
    SDL_Log("Couldn't initialize SDL: %s", SDL_GetError());
    return SDL_APP_FAILURE;
  }

  SDL_PropertiesID gpu_device_properties = GetGpuDeviceProperties();
  SDL_GPUDevice* device =
      SDL_CreateGPUDeviceWithProperties(gpu_device_properties);
  if (device == nullptr) {
    SDL_Log("Failed to create GPU device: %s", SDL_GetError());
  }
  SDL_DestroyProperties(gpu_device_properties);

  if (!kSdlHasOpenXrSupport) {
    SDL_Log("SDL3 library does not have OpenXR support");
  } else if (xr_instance == XR_NULL_HANDLE) {
    SDL_Log("XR instance unavailable");
  } else {
    SDL_Log("XR instance initialized");
  }

  if (!SDL_CreateWindowAndRenderer("Boson", 1280, 720, GetSdlWindowFlags(),
                                   &window, &renderer)) {
    SDL_Log("Couldn't create window/renderer: %s", SDL_GetError());
    return SDL_APP_FAILURE;
  }
  SDL_SetRenderLogicalPresentation(renderer, 1280, 720,
                                   SDL_LOGICAL_PRESENTATION_LETTERBOX);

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
  // Milliseconds to seconds.
  const double now = static_cast<double>(SDL_GetTicks()) / 1000.0;
  // Choose the color for this frame. The sine wave trick makes it fade
  // between colors smoothly.
  const float red = static_cast<float>(0.5 + 0.5 * SDL_sin(now));
  const float green =
      static_cast<float>(0.5 + 0.5 * SDL_sin(now + SDL_PI_D * 2 / 3));
  const float blue =
      static_cast<float>(0.5 + 0.5 * SDL_sin(now + SDL_PI_D * 4 / 3));
  SDL_SetRenderDrawColorFloat(renderer, red, green, blue,
                              SDL_ALPHA_OPAQUE_FLOAT);

  // Clear the window to the draw color and put it on the screen.
  SDL_RenderClear(renderer);
  SDL_RenderPresent(renderer);

  if (frame_limit != 0 && ++frame_count >= frame_limit) {
    return SDL_APP_SUCCESS;
  }
  return SDL_APP_CONTINUE;
}

// Runs once at shutdown.
void SDL_AppQuit(void* appstate, SDL_AppResult result) {
  // SDL cleans up the window and renderer.
}

int SDLCALL AppMain(int argc, char* argv[]) {
  SDL_Log("Hello, SDL!");
  return SDL_EnterAppMainCallbacks(argc, argv, SDL_AppInit, SDL_AppIterate,
                                   SDL_AppEvent, SDL_AppQuit);
}
