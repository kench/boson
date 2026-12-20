// macOS only: publishes frames with SyphonSender and receives them back with
// a Syphon client, as OBS's Syphon Client source would.

// Keep assert() active in every build type.
#undef NDEBUG
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include <SDL3/SDL.h>
#import <Syphon/SyphonMetalClient.h>
#import <Syphon/SyphonServerDirectory.h>

#include <cassert>
#include <cstdio>

#include "syphon-sender.h"

namespace {

constexpr char kName[] = "Boson test";
constexpr int kWidth = 64;
constexpr int kHeight = 32;
// Byte offset of the pixel at `x`, `y` in a frame read back from Syphon.
constexpr int Offset(int x, int y) { return (y * kWidth + x) * 4; }
// Syphon surfaces are bottom-up (row 0 is the bottom of the image), the way
// OpenGL clients such as OBS read them, and SyphonMetalClient hands them back
// as they are. So the top-right quarter drawn red is in the last rows. The
// other two pixels would be red if the frame were upside down or mirrored.
constexpr int kRed = Offset(kWidth * 3 / 4, kHeight * 3 / 4);
constexpr int kClearIfUpright = Offset(kWidth * 3 / 4, kHeight / 4);
constexpr int kClearIfNotMirrored = Offset(kWidth / 4, kHeight * 3 / 4);

// Transparent, with the top-right quarter opaque red.
void DrawFrame(SDL_Renderer* renderer, SDL_Texture* frame) {
  SDL_SetRenderTarget(renderer, frame);
  SDL_SetRenderDrawColor(renderer, 0, 0, 0, SDL_ALPHA_TRANSPARENT);
  SDL_RenderClear(renderer);
  SDL_SetRenderDrawColor(renderer, 255, 0, 0, SDL_ALPHA_OPAQUE);
  const SDL_FRect top_right = {kWidth / 2.0f, 0, kWidth / 2.0f, kHeight / 2.0f};
  SDL_RenderFillRect(renderer, &top_right);
  SDL_SetRenderTarget(renderer, nullptr);
}

// Lets Syphon's notifications (server announcements, client connections)
// arrive.
void RunLoopFor(double seconds) {
  [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:seconds]];
}

// Copies `texture` (BGRA, kWidth x kHeight) into `buffer`.
void ReadPixels(id<MTLCommandQueue> queue, id<MTLTexture> texture, id<MTLBuffer> buffer) {
  id<MTLCommandBuffer> commands = [queue commandBuffer];
  id<MTLBlitCommandEncoder> blit = [commands blitCommandEncoder];
  [blit copyFromTexture:texture
                   sourceSlice:0
                   sourceLevel:0
                  sourceOrigin:MTLOriginMake(0, 0, 0)
                    sourceSize:MTLSizeMake(kWidth, kHeight, 1)
                      toBuffer:buffer
             destinationOffset:0
        destinationBytesPerRow:kWidth * 4
      destinationBytesPerImage:kWidth * kHeight * 4];
  [blit endEncoding];
  [commands commit];
  [commands waitUntilCompleted];
}

}  // namespace

int main() {
  @autoreleasepool {
    assert(SDL_Init(SDL_INIT_VIDEO));
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, SyphonSender::kRenderDrivers);
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    assert(SDL_CreateWindowAndRenderer("Boson Syphon test", kWidth, kHeight, SDL_WINDOW_HIDDEN,
                                       &window, &renderer));
    std::printf("renderer: %s\n", SDL_GetRendererName(renderer));

    auto sender = SyphonSender::Create(renderer, kName);
    assert(sender != nullptr);

    // Find the server, as a client app would.
    NSString* name = [NSString stringWithUTF8String:kName];
    NSDictionary* description = nil;
    for (int i = 0; i < 200 && description == nil; ++i) {
      RunLoopFor(0.05);
      description = [[SyphonServerDirectory sharedDirectory] serversMatchingName:name appName:nil]
                        .firstObject;
    }
    assert(description != nil);
    std::printf("found the server\n");

    id<MTLDevice> device = MTLCreateSystemDefaultDevice();
    assert(device != nil);
    SyphonMetalClient* client = [[SyphonMetalClient alloc] initWithServerDescription:description
                                                                              device:device
                                                                             options:nil
                                                                     newFrameHandler:nil];
    assert(client != nil && client.isValid);
    id<MTLCommandQueue> queue = [device newCommandQueue];
    id<MTLBuffer> pixels = [device newBufferWithLength:kWidth * kHeight * 4
                                               options:MTLResourceStorageModeShared];

    // The sender publishes one frame behind, and only once the client has
    // connected, so send frames until one arrives.
    bool received = false;
    for (int i = 0; i < 300 && !received; ++i) {
      SDL_Texture* frame = sender->NextFrame(kWidth, kHeight);
      assert(frame != nullptr);
      DrawFrame(renderer, frame);
      sender->Send();
      RunLoopFor(0.01);
      if (!client.hasNewFrame) {
        continue;
      }
      id<MTLTexture> image = [client newFrameImage];
      if (image == nil) {
        continue;
      }
      assert(image.width == kWidth && image.height == kHeight);
      ReadPixels(queue, image, pixels);
      const auto* bytes = static_cast<const unsigned char*>(pixels.contents);
      // Wait for the red quarter: the first frames can be empty.
      received = bytes[kRed + 3] != 0 || bytes[kClearIfUpright + 3] != 0;
      if (received) {
        std::printf("top right BGRA: %d %d %d %d\n", bytes[kRed], bytes[kRed + 1], bytes[kRed + 2],
                    bytes[kRed + 3]);
        std::printf("alpha where an upside-down or mirrored frame is red: %d %d\n",
                    bytes[kClearIfUpright + 3], bytes[kClearIfNotMirrored + 3]);
        assert(bytes[kRed] == 0 && bytes[kRed + 1] == 0 && bytes[kRed + 2] == 255 &&
               bytes[kRed + 3] == 255);
        assert(bytes[kClearIfUpright + 3] == 0);
        assert(bytes[kClearIfNotMirrored + 3] == 0);
      }
    }
    assert(received);

    [client stop];
    sender.reset();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    std::printf("syphon: received the frame\n");
  }
  return 0;
}
