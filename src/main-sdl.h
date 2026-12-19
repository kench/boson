#ifndef BOSON_SRC_MAIN_SDL_H_
#define BOSON_SRC_MAIN_SDL_H_

#include <SDL3/SDL.h>

// Entry point handed to SDL_RunApp(). Runs the app through SDL's main
// callbacks (SDL_AppInit, SDL_AppIterate, SDL_AppEvent and SDL_AppQuit).
int SDLCALL AppMain(int argc, char* argv[]);

#endif  // BOSON_SRC_MAIN_SDL_H_
