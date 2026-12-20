// Windows only: sends a frame with SpoutSender and receives it back with a
// Spout receiver, as OBS's Spout2 plugin would.

// Keep assert() active in every build type.
#undef NDEBUG
#include <SDL3/SDL.h>
#include <SpoutDX/SpoutDX.h>

#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>

#include "spout-sender.h"

namespace {

constexpr char kName[] = "Boson test";
constexpr int kWidth = 64;
constexpr int kHeight = 32;
// Byte offsets of a pixel in the left (transparent) and right (red) halves.
constexpr int kLeft = (kHeight / 2 * kWidth + 2) * 4;
constexpr int kRight = (kHeight / 2 * kWidth + kWidth - 2) * 4;

// Left half transparent, right half opaque red.
void DrawFrame(SDL_Renderer* renderer, SDL_Texture* frame) {
  SDL_SetRenderTarget(renderer, frame);
  SDL_SetRenderDrawColor(renderer, 0, 0, 0, SDL_ALPHA_TRANSPARENT);
  SDL_RenderClear(renderer);
  SDL_SetRenderDrawColor(renderer, 255, 0, 0, SDL_ALPHA_OPAQUE);
  const SDL_FRect right = {kWidth / 2.0f, 0, kWidth / 2.0f, kHeight};
  SDL_RenderFillRect(renderer, &right);
  SDL_SetRenderTarget(renderer, nullptr);
}

}  // namespace

int main() {
  assert(SDL_Init(SDL_INIT_VIDEO));
  SDL_SetHint(SDL_HINT_RENDER_DRIVER, SpoutSender::kRenderDrivers);
  SDL_Window* window = nullptr;
  SDL_Renderer* renderer = nullptr;
  assert(SDL_CreateWindowAndRenderer("Boson Spout test", kWidth, kHeight,
                                     SDL_WINDOW_HIDDEN, &window, &renderer));
  std::printf("renderer: %s\n", SDL_GetRendererName(renderer));

  auto sender = SpoutSender::Create(renderer, kName);
  assert(sender != nullptr);
  SDL_Texture* frame =
      SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                        SDL_TEXTUREACCESS_TARGET, kWidth, kHeight);
  assert(frame != nullptr);

  spoutDX receiver;
  assert(receiver.OpenDirectX11());
  receiver.SetReceiverName(kName);

  // The receiver reads frames a step behind (double-buffered), so send a
  // few until one arrives.
  std::vector<unsigned char> pixels;
  bool received = false;
  for (int i = 0; i < 60 && !received; ++i) {
    DrawFrame(renderer, frame);
    assert(sender->Send(frame));
    if (!receiver.ReceiveImage(pixels.empty() ? nullptr : pixels.data(), kWidth,
                               kHeight)) {
      SDL_Delay(10);
      continue;
    }
    if (receiver.IsUpdated()) {
      assert(receiver.GetSenderWidth() == kWidth);
      assert(receiver.GetSenderHeight() == kHeight);
      std::printf("sender format: %d\n",
                  static_cast<int>(receiver.GetSenderFormat()));
      assert(receiver.GetSenderFormat() == DXGI_FORMAT_B8G8R8A8_UNORM);
      pixels.assign(kWidth * kHeight * 4, 0);
      continue;
    }
    // The first reads can be of an empty staging texture; wait for red.
    received = !pixels.empty() && pixels[kRight + 3] != 0;
    SDL_Delay(10);
  }
  assert(received);

  // BGRA, as the texture stores it.
  const unsigned char* left = &pixels[kLeft];
  const unsigned char* right = &pixels[kRight];
  std::printf("left %d %d %d %d, right %d %d %d %d\n", left[0], left[1],
              left[2], left[3], right[0], right[1], right[2], right[3]);
  assert(left[3] == 0);
  assert(right[0] == 0 && right[1] == 0 && right[2] == 255 && right[3] == 255);

  receiver.ReleaseReceiver();
  receiver.CloseDirectX11();
  sender.reset();
  SDL_DestroyTexture(frame);
  SDL_DestroyRenderer(renderer);
  SDL_DestroyWindow(window);
  SDL_Quit();
  std::puts("spout: all tests passed");
  return 0;
}
