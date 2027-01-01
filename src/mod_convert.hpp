#pragma once
#include <vector>

namespace modding {
using Bytes = std::vector<unsigned char>;
struct Replacement {
  int type;
  Bytes model, texture;
};
Bytes convert(const std::vector<Replacement> &);
} // namespace modding
