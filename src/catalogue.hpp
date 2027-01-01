#pragma once
#include "document.hpp"
#include <map>

namespace editor {
// The name in a BMS record may be a script alias unrelated to the mesh.
// Resolve stock file stems separately, leaving the original alias untouched.
inline std::string modelName(const Object &o) {
  if (o.type == 6001)
    return "Player start";
  if (o.type == 6005)
    return "Waypoint";
#ifdef OPENBHD_ENGINE
  static const std::map<int, std::string> names = {
#include "items.inc"
  };
  auto found = names.find(o.type);
  if (found != names.end())
    return found->second;
#endif
  auto alias = o.model;
  for (char &c : alias)
    if (c >= 'A' && c <= 'Z')
      c += 32;
  if (alias.empty() || alias == "null")
    return "Type " + std::to_string(o.type);
  return o.model;
}
} // namespace editor
