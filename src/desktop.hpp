#pragma once
#include <SDL3/SDL.h>

namespace desktop {
void monitor();
void icon(SDL_Window *window);
void attach(SDL_Window *window);
void detach();
}
