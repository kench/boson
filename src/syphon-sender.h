#ifndef BOSON_SRC_SYPHON_SENDER_H_
#define BOSON_SRC_SYPHON_SENDER_H_

// macOS only: Syphon shares Metal textures between apps.

#include <SDL3/SDL.h>

#include <memory>

// Shares frames drawn with SDL's metal renderer as a Syphon server, so OBS
// (its built-in Syphon Client source) and other apps can use them directly,
// alpha included, without capturing the window.
//
// SDL doesn't expose its Metal textures, so the sender makes its own frames:
// IOSurfaces that SDL draws into as render targets, and that the sender also
// wraps as Metal textures for Syphon.
class SyphonSender {
 public:
  // The renderer SDL should use for Syphon; set it with SDL_HINT_RENDER_DRIVER
  // before creating the renderer.
  static constexpr char kRenderDrivers[] = "metal,opengl,software";

  // Returns null, after logging why, unless `renderer` is SDL's metal
  // renderer and the server starts. `name` is what clients see.
  static std::unique_ptr<SyphonSender> Create(SDL_Renderer* renderer,
                                              const char* name);
  ~SyphonSender();

  SyphonSender(const SyphonSender&) = delete;
  SyphonSender& operator=(const SyphonSender&) = delete;

  // Returns the render target to draw the next frame into, `width` x
  // `height` pixels in SDL_PIXELFORMAT_ARGB8888, or null if it couldn't be
  // made. Owned by the sender; valid until a call with another size.
  SDL_Texture* NextFrame(int width, int height);

  // Publishes a frame, one behind: the one drawn into the NextFrame()
  // texture before the latest. SDL and Syphon use separate Metal command
  // queues, so the latest frame might not be finished on the GPU yet; a
  // frame later it has been, as frames are paced by the display (vsync).
  // Call it after drawing, once the renderer's target has been set back.
  void Send();

 private:
  struct Impl;
  explicit SyphonSender(std::unique_ptr<Impl> impl);

  std::unique_ptr<Impl> impl_;
};

#endif  // BOSON_SRC_SYPHON_SENDER_H_
