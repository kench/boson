#include "syphon-sender.h"

#import <CoreVideo/CoreVideo.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#import <Syphon/SyphonMetalServer.h>

#include <array>

namespace {

// Frames in flight: one SDL is drawing, one Syphon is copying, one spare so
// SDL never draws into a frame Syphon may still be reading.
constexpr int kFrameCount = 3;

}  // namespace

// The same IOSurface seen two ways: as SDL's render target and as a Metal
// texture for Syphon.
struct SyphonFrame {
  CVPixelBufferRef pixels = nullptr;
  SDL_Texture* texture = nullptr;
  id<MTLTexture> metal = nil;
};

struct SyphonSender::Impl {
  SDL_Renderer* renderer = nullptr;
  id<MTLDevice> device = nil;
  id<MTLCommandQueue> queue = nil;
  SyphonMetalServer* server = nil;
  std::array<SyphonFrame, kFrameCount> frames;
  int width = 0;
  int height = 0;
  int latest = -1;    // The frame NextFrame() last returned.
  int previous = -1;  // The one before it, which Send() publishes.

  ~Impl() {
    [server stop];
    DestroyFrames();
  }

  void DestroyFrames() {
    for (SyphonFrame& frame : frames) {
      frame.metal = nil;
      SDL_DestroyTexture(frame.texture);
      if (frame.pixels != nullptr) {
        CVPixelBufferRelease(frame.pixels);
      }
      frame = {};
    }
    latest = -1;
    previous = -1;
  }

  bool CreateFrame(SyphonFrame& frame) {
    NSDictionary* attributes = @{
      (id)kCVPixelBufferIOSurfacePropertiesKey : @{},
      (id)kCVPixelBufferMetalCompatibilityKey : @YES,
    };
    if (CVPixelBufferCreate(kCFAllocatorDefault, width, height, kCVPixelFormatType_32BGRA,
                            (__bridge CFDictionaryRef)attributes,
                            &frame.pixels) != kCVReturnSuccess) {
      SDL_Log("Syphon: couldn't create a %dx%d pixel buffer", width, height);
      return false;
    }
    // SDL_PIXELFORMAT_ARGB8888 is BGRA in memory, as the pixel buffer is.
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_FORMAT_NUMBER, SDL_PIXELFORMAT_ARGB8888);
    SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_ACCESS_NUMBER, SDL_TEXTUREACCESS_TARGET);
    SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_WIDTH_NUMBER, width);
    SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_HEIGHT_NUMBER, height);
    SDL_SetPointerProperty(props, SDL_PROP_TEXTURE_CREATE_METAL_PIXELBUFFER_POINTER, frame.pixels);
    frame.texture = SDL_CreateTextureWithProperties(renderer, props);
    SDL_DestroyProperties(props);
    if (frame.texture == nullptr) {
      SDL_Log("Syphon: couldn't create a frame: %s", SDL_GetError());
      return false;
    }
    SDL_SetTextureBlendMode(frame.texture, SDL_BLENDMODE_BLEND);

    MTLTextureDescriptor* descriptor =
        [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                           width:static_cast<NSUInteger>(width)
                                                          height:static_cast<NSUInteger>(height)
                                                       mipmapped:NO];
    descriptor.usage = MTLTextureUsageShaderRead;
    frame.metal = [device newTextureWithDescriptor:descriptor
                                         iosurface:CVPixelBufferGetIOSurface(frame.pixels)
                                             plane:0];
    if (frame.metal == nil) {
      SDL_Log("Syphon: couldn't wrap a frame as a Metal texture");
      return false;
    }
    return true;
  }
};

std::unique_ptr<SyphonSender> SyphonSender::Create(SDL_Renderer* renderer, const char* name) {
  @autoreleasepool {
    auto* layer = (__bridge CAMetalLayer*)SDL_GetRenderMetalLayer(renderer);
    if (layer == nil || layer.device == nil) {
      SDL_Log("Syphon is off: it needs SDL's metal renderer, not %s",
              SDL_GetRendererName(renderer));
      return nullptr;
    }
    auto impl = std::make_unique<Impl>();
    impl->renderer = renderer;
    impl->device = layer.device;
    impl->queue = [impl->device newCommandQueue];
    impl->server = [[SyphonMetalServer alloc] initWithName:[NSString stringWithUTF8String:name]
                                                    device:impl->device
                                                   options:nil];
    if (impl->queue == nil || impl->server == nil) {
      SDL_Log("Syphon is off: the server couldn't start");
      return nullptr;
    }
    SDL_Log("Syphon: sharing frames as \"%s\"", name);
    return std::unique_ptr<SyphonSender>(new SyphonSender(std::move(impl)));
  }
}

SyphonSender::SyphonSender(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}

SyphonSender::~SyphonSender() {
  @autoreleasepool {
    impl_.reset();
  }
}

SDL_Texture* SyphonSender::NextFrame(int width, int height) {
  @autoreleasepool {
    Impl& impl = *impl_;
    if (width != impl.width || height != impl.height) {
      impl.DestroyFrames();
      impl.width = width;
      impl.height = height;
      for (SyphonFrame& frame : impl.frames) {
        if (!impl.CreateFrame(frame)) {
          impl.DestroyFrames();
          impl.width = 0;
          impl.height = 0;
          return nullptr;
        }
      }
    }
    impl.previous = impl.latest;
    impl.latest = (impl.latest + 1) % kFrameCount;
    return impl.frames[impl.latest].texture;
  }
}

void SyphonSender::Send() {
  @autoreleasepool {
    Impl& impl = *impl_;
    if (impl.previous < 0 || !impl.server.hasClients) {
      return;
    }
    id<MTLCommandBuffer> commands = [impl.queue commandBuffer];
    // Syphon surfaces are bottom-up, like OpenGL textures, and clients such
    // as OBS read them that way; SDL draws top-down, Metal's way. flipped:YES
    // has Syphon turn the frame over as it copies it.
    [impl.server publishFrameTexture:impl.frames[impl.previous].metal
                     onCommandBuffer:commands
                         imageRegion:NSMakeRect(0, 0, impl.width, impl.height)
                             flipped:YES];
    [commands commit];
  }
}
