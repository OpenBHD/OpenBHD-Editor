#pragma once
#include <SDL3/SDL.h>

namespace desktop {
void monitor();
void attach(SDL_Window *window);
void detach();
}
