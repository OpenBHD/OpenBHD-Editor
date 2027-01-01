#pragma once
#include <cstdint>
#include <string>
struct Canvas;

bool hasIcon(const std::string &action);
void drawIcon(Canvas &canvas, const std::string &action, int x, int y,
              uint32_t color);
