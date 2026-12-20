#ifndef BOSON_SRC_SPOUT_SENDER_H_
#define BOSON_SRC_SPOUT_SENDER_H_

// Windows only: Spout shares DirectX textures between apps.

#include <SDL3/SDL.h>

#include <memory>

class spoutDX;

// Shares frames drawn with SDL's direct3d11 renderer as a Spout sender, so
// OBS (with the Spout2 plugin) and other apps can use them directly, alpha
// included, without capturing the window.
class SpoutSender {
 public:
  // The renderer SDL should use for Spout; set it with SDL_HINT_RENDER_DRIVER
  // before creating the renderer.
  static constexpr char kRenderDrivers[] =
      "direct3d11,direct3d12,opengl,software";

  // Returns null, after logging why, unless `renderer` is SDL's direct3d11
  // renderer and Spout starts. `name` is what receivers see.
  static std::unique_ptr<SpoutSender> Create(SDL_Renderer* renderer,
                                             const char* name);
  ~SpoutSender();

  SpoutSender(const SpoutSender&) = delete;
  SpoutSender& operator=(const SpoutSender&) = delete;

  // Sends `texture`, a render target of the renderer, as the next frame.
  // Flushes the renderer first so the texture holds what was drawn.
  bool Send(SDL_Texture* texture);

 private:
  SpoutSender(SDL_Renderer* renderer, std::unique_ptr<spoutDX> spout);

  SDL_Renderer* renderer_;
  std::unique_ptr<spoutDX> spout_;
};

#endif  // BOSON_SRC_SPOUT_SENDER_H_
