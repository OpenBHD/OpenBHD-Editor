#pragma once
#include <stdexcept>
#include <string>
namespace wac {
using std::string;
constexpr size_t limit = 1024 * 1024;
inline string utf8(const string &data) {
  string s;
  for (unsigned char c : data) {
    if (c >= 128)
      s += char(192 | (c >> 6));
    s += char(c >= 128 ? 128 | (c & 63) : c);
  }
  return s;
}
inline string latin(const char *data, const string &ending) {
  string out;
  while (data && *data) {
    unsigned char c = *data++;
    if (c == 13 || c == 10) {
      if (c == 13 && *data == 10)
        ++data;
      out += ending;
    } else if (c < 128)
      out += char(c);
    else if ((c == 194 || c == 195) && (*data & 192) == 128)
      out += char(((c & 3) << 6) | (*data++ & 63));
    else
      throw std::runtime_error("WAC scripts require Latin-1 text");
    if (out.size() > limit)
      throw std::runtime_error("Clipboard too large");
  }
  return out;
}
} // namespace wac
