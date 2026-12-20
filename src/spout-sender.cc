#include "spout-sender.h"

#include <SpoutDX/SpoutDX.h>
#include <d3d11.h>

#include <cstring>
#include <utility>

std::unique_ptr<SpoutSender> SpoutSender::Create(SDL_Renderer* renderer,
                                                 const char* name) {
  const char* driver = SDL_GetRendererName(renderer);
  if (driver == nullptr || std::strcmp(driver, "direct3d11") != 0) {
    SDL_Log("Spout is off: it needs SDL's direct3d11 renderer, not %s",
            driver != nullptr ? driver : "none");
    return nullptr;
  }
  auto* device = static_cast<ID3D11Device*>(
      SDL_GetPointerProperty(SDL_GetRendererProperties(renderer),
                             SDL_PROP_RENDERER_D3D11_DEVICE_POINTER, nullptr));
  if (device == nullptr) {
    SDL_Log("Spout is off: no Direct3D 11 device");
    return nullptr;
  }
  auto spout = std::make_unique<spoutDX>();
  // Share SDL's device, so the texture can be copied without leaving the GPU.
  if (!spout->OpenDirectX11(device) || !spout->SetSenderName(name)) {
    SDL_Log("Spout is off: couldn't start the sender");
    return nullptr;
  }
  SDL_Log("Sharing alerts over Spout as \"%s\"", name);
  return std::unique_ptr<SpoutSender>(
      new SpoutSender(renderer, std::move(spout)));
}

SpoutSender::SpoutSender(SDL_Renderer* renderer, std::unique_ptr<spoutDX> spout)
    : renderer_(renderer), spout_(std::move(spout)) {}

SpoutSender::~SpoutSender() {
  spout_->ReleaseSender();
  // Releases only Spout's own references; the device stays SDL's.
  spout_->CloseDirectX11();
}

bool SpoutSender::Send(SDL_Texture* texture) {
  auto* d3d_texture = static_cast<ID3D11Texture2D*>(
      SDL_GetPointerProperty(SDL_GetTextureProperties(texture),
                             SDL_PROP_TEXTURE_D3D11_TEXTURE_POINTER, nullptr));
  if (d3d_texture == nullptr) {
    return false;
  }
  // SDL batches drawing; make sure it has reached the texture.
  SDL_FlushRenderer(renderer_);
  return spout_->SendTexture(d3d_texture);
}
