#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include "main-sdl.h"

int main(int argc, char* argv[]) {
  SDL_Log("Hello, world!");
  return SDL_RunApp(argc, argv, AppMain, nullptr);
}
