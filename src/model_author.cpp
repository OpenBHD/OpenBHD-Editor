#include "atomic.hpp"
#include "icons.hpp"
#include "interface.hpp"
#include "model.hpp"
#include "surface.hpp"
#include <cstdio>
#include <charconv>
#include "model_numeric.inl"
namespace {
enum EditButton {
  Axis,
  Mirror,
  Flip,
  Center,
  Smaller,
  Larger,
  Undo,
  Redo,
  Key,
  Remove,
  Previous,
  Play,
  Next,
  CopyKey,
  PasteKey,
  MoveBack,
  MoveForward,
  Curve,
  Shorten,
  Lengthen,
  Slower,
  Faster,
  Channel,
  Animation = 100,
  Mesh,
  Material,
  Operation = 110,
  Tone = 120,
  MaterialPreset = 130,
  ClearMaps = 140,
  FaceMode,
  PartMode,
  DuplicatePart,
  DeletePart,
  Numeric = 150
};
constexpr int side = 232;
static string value(double v) {
  char buffer[48];
  std::snprintf(buffer, sizeof buffer, "%.4g", v);
  return buffer;
}
} // namespace

void ModelViewer::importObj(const fs::path &file) {
  ModelViewer next;
  next.imported = model::readObj(file, next.edit);
  next.name = file.filename().u8string();
  next.triangles = next.imported.corners.size() / 3;
  next.extent = next.imported.extent;
  *this = std::move(next);
}
void ModelViewer::exportObj(const fs::path &file) {
#ifdef OPENBHD_MCP
  if (file.extension() == ".glb" || file.extension() == ".GLB") {
    writeAtomic(file, model::staticGlb(geometry(), edit));
    saved = edit.revision;
    status = "Exported static GLB with material values for Mod manager.";
    return;
  }
#endif
  model::writeObj(file, geometry(), edit);
  saved = edit.revision;
  status = "Exported geometry, UVs, normals, material and rigid keys.";
}
void ModelViewer::remember() {
  // Geometry snapshots are shared by material and keyframe changes.
  size_t bytes = 0;
  auto last = edit.geometry;
  for (auto it = undo.rbegin(); it != undo.rend(); ++it) {
    if (it->geometry && it->geometry != last)
      bytes += it->geometry->corners.capacity() * sizeof(model::Corner);
    if (bytes > 48 * 1024 * 1024) {
      undo.erase(undo.begin(), it.base());
      break;
    }
    last = it->geometry;
  }
  if (undo.size() >= 50)
    undo.erase(undo.begin());
  undo.push_back(edit);
  redo.clear();
  edit.revision = ++serial;
}
void ModelViewer::tick() {
  if (!running)
    return;
  subframe += edit.fps;
  frame = (frame + subframe / 20) % (edit.end + 1);
  subframe %= 20;
}
void ModelViewer::seek(int n) {
  running = false;
  subframe = 0;
  frame = std::clamp(n, 0, edit.end);
}
void ModelViewer::animate() {
  tab = 0;
  modify(Key);
}
void ModelViewer::clipCommand(int cmd) {
  if (cmd == CopyKey) {
    clipboard = model::sample(edit, frame);
    clipboardEase = edit.curve(frame);
    copied = true;
    status = "Copied pose at frame " + to_string(frame);
    return;
  }
  if (cmd == MoveBack || cmd == MoveForward) {
    int target = frame + (cmd == MoveBack ? -1 : 1);
    if (!edit.keys.count(frame) || target < 0 || target > edit.end ||
        edit.keys.count(target)) {
      status = "Select a key and move it to a free frame.";
      return;
    }
    remember();
    auto key = edit.keys.extract(frame);
    key.key() = target;
    edit.keys.insert(std::move(key));
    auto ease = edit.easing.extract(frame);
    if (ease) {
      ease.key() = target;
      edit.easing.insert(std::move(ease));
    }
    seek(target);
    return;
  }
  if (cmd == Shorten || cmd == Lengthen) {
    int amount = (SDL_GetModState() & SDL_KMOD_SHIFT) ? 1 : 10;
    int end = std::clamp(edit.end + (cmd == Shorten ? -amount : amount), 1, 3600);
    if (!edit.keys.empty() && edit.keys.rbegin()->first > end) {
      status = "Move or delete keys past the new end first.";
      return;
    }
    if (end != edit.end) {
      remember();
      edit.end = end;
      seek(frame);
    }
    return;
  }
  if (cmd == Slower || cmd == Faster) {
    int fps = std::clamp(edit.fps + (cmd == Slower ? -1 : 1), 1, 60);
    if (fps != edit.fps) {
      remember();
      edit.fps = fps;
    }
    return;
  }
  if (cmd == PasteKey && !copied) {
    status = "Copy a pose first.";
    return;
  }
  auto pose = model::sample(edit, frame);
  int curve = edit.curve(frame);
  remember();
  edit.keys[frame] = cmd == PasteKey ? clipboard : pose;
  edit.easing[frame] = cmd == PasteKey ? clipboardEase : (curve + 1) % 3;
}
void ModelViewer::modify(int cmd) {
  status.clear();
  if (cmd >= Numeric) {
    running = false;
    field = cmd - Numeric;
    number.clear();
    status = "Enter a value and press Enter. Esc cancels.";
    return;
  }
  if (cmd == Play) {
    running = !running;
    return;
  }
  running = false;
  if ((cmd == PasteKey || cmd == Curve || cmd == Key ||
       (cmd >= Channel && cmd < Animation)) &&
      !edit.keys.count(frame) && edit.keys.size() >= 2048) {
    status = "The clip already has 2048 keys.";
    return;
  }
  if (cmd >= CopyKey && cmd < Channel)
    return clipCommand(cmd);
  if (cmd == Previous || cmd == Next)
    return seek(frame + (cmd == Next ? 1 : -1));
  if (cmd == Undo || cmd == Redo) {
    auto &from = cmd == Undo ? undo : redo;
    auto &to = cmd == Undo ? redo : undo;
    if (from.empty())
      return;
    to.push_back(std::move(edit));
    edit = std::move(from.back());
    from.pop_back();
    seek(frame);
    extent = geometry().extent;
    faces.clear();
    face = -1;
    part.clear();
    return;
  }
  if (cmd >= Animation) {
    if (cmd <= Material) {
      tab = cmd - Animation;
      faces.clear();
      return;
    }
    if (cmd == FaceMode || cmd == PartMode) {
      parts = cmd == PartMode;
      selectPart();
      return;
    }
    if (cmd == DuplicatePart || cmd == DeletePart) {
      editPart(cmd == DuplicatePart ? 9 : 10);
      return;
    }
    if (cmd == ClearMaps) {
      hasMaps = false;
      maps = {};
      return;
    }
    if (cmd >= MaterialPreset) {
      constexpr model::Material presets[] = {{.46, .49, .51, .26, .94},
                                             {.075, .09, .044, .73, .015},
                                             {.54, .33, .15, .84, 0},
                                             {.025, .025, .029, .7, 0}};
      remember();
      edit.material = presets[cmd - MaterialPreset];
    } else if (cmd >= Tone) {
      int slot = (cmd - Tone) / 2;
      auto next =
          std::clamp(edit.material[slot] + ((cmd - Tone) % 2 ? .05 : -.05), 0., 1.);
      if (next != edit.material[slot]) {
        remember();
        edit.material[slot] = next;
      }
    } else
      changeMesh(model::Operation(cmd - Operation));
    return;
  }
  if ((cmd == Remove && !edit.keys.count(frame)) ||
      (cmd == Key && edit.keys.count(frame)))
    return;
  if ((cmd == Smaller && edit.scale <= 1. / 64) || (cmd == Larger && edit.scale >= 64))
    return;
  auto pose = model::sample(edit, frame);
  remember();
  switch (cmd) {
  case Axis:
    edit.swapYZ = !edit.swapYZ;
    break;
  case Flip:
    edit.flip = !edit.flip;
    break;
  case Mirror:
    edit.mirror = !edit.mirror;
    break;
  case Center:
    edit.center = !edit.center;
    break;
  case Smaller:
    edit.scale *= .5;
    break;
  case Larger:
    edit.scale *= 2;
    break;
  case Remove:
    edit.keys.erase(frame);
    edit.easing.erase(frame);
    break;
  case Key:
    edit.keys[frame] = pose;
    break;
  default: {
    int channel = (cmd - Channel) / 2;
    double sign = (cmd - Channel) % 2 ? 1 : -1;
    double step = channel == 4   ? .05
                  : channel >= 3 ? 5.
                                 : std::max(.0001, extent * edit.scale * .025);
    pose.at(channel) =
        std::clamp(pose.at(channel) + sign * step, channel == 4 ? .05 : -100000.,
                   channel == 4 ? 20. : 100000.);
    edit.keys[frame] = pose;
  }
  }
}
void ModelViewer::authorEvent(const SDL_Event &e) {
  if (e.type == SDL_EVENT_KEY_DOWN) {
    if (e.key.mod & SDL_KMOD_CTRL) {
      if (tab == 1 && parts && e.key.key == SDLK_D && !e.key.repeat)
        modify(DuplicatePart);
      if (tab == 0 && e.key.key == SDLK_C)
        modify(CopyKey);
      if (tab == 0 && e.key.key == SDLK_V)
        modify(PasteKey);
      if (tab == 0 && e.key.key == SDLK_LEFT)
        modify(MoveBack);
      if (tab == 0 && e.key.key == SDLK_RIGHT)
        modify(MoveForward);
      if (e.key.key == SDLK_Z)
        modify(Undo);
      if (e.key.key == SDLK_Y)
        modify(Redo);
    } else if (e.key.key == SDLK_SPACE && !e.key.repeat)
      modify(Play);
    else if (e.key.key == SDLK_LEFT)
      modify(Previous);
    else if (e.key.key == SDLK_RIGHT)
      modify(Next);
    else if (e.key.key == SDLK_HOME)
      seek(0);
    else if (e.key.key == SDLK_END)
      seek(edit.end);
    else if (e.key.key == SDLK_K || e.key.key == SDLK_INSERT)
      modify(Key);
    else if (e.key.key == SDLK_PAGEUP || e.key.key == SDLK_PAGEDOWN)
      browse(e.key.key == SDLK_PAGEUP ? -1 : 1);
    else if (e.key.key == SDLK_DELETE)
      modify(tab == 1 ? (parts ? int(DeletePart) : Operation + model::Erase)
                      : int(Remove));
  }
  auto at = [&](int x) {
    seek(int(std::round((x - 16) * double(edit.end) / std::max(1, width - side - 32))));
  };
  if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) {
    SDL_Point pt{int(e.button.x), int(e.button.y)};
    if (!(tab == 1 && parts) && pt.x >= 8 && pt.x < width - side - 8 &&
        pt.y >= height - 75 && pt.y <= height - 35) {
      scrub = true;
      at(pt.x);
      return;
    }
    for (auto &b : buttons)
      if (SDL_PointInRect(&pt, &b.r))
        return modify(b.code);
    if (tab == 1 && pt.x >= 0 && pt.y >= 76 && pt.x < width - side &&
        pt.y < height - 106) {
      size_t id = size_t(pt.y - 76) * (width - side) + pt.x;
      face = id < faces.size() ? faces[id] : -1;
      if (e.button.clicks == 2)
        parts = true;
      selectPart();
      status.clear();
    }
  }
  if (e.type == SDL_EVENT_MOUSE_MOTION && scrub)
    at(int(e.motion.x));
  if (e.type == SDL_EVENT_MOUSE_BUTTON_UP || e.type == SDL_EVENT_WINDOW_FOCUS_LOST)
    scrub = false;
}
void ModelViewer::author(Canvas &c, const Palette &p) {
  int edge = width - side;
  auto box = [&](int x, int y, int w, int h, uint32_t color) {
    for (int j = y; j < y + h; ++j)
      std::fill_n(c.pixels.begin() + size_t(j) * width + x, w, color);
  };
  buttons.clear();
  auto button = [&](int x, int y, int w, string label, int code, bool active = false,
                    string icon = "") {
    box(x, y, w, 26, active ? p.accent : p.line);
    box(x + 1, y + 1, w - 2, 24, active ? p.active : p.field);
    if (icon.empty() && code < Numeric) {
      if (label == "+" || label == "-") {
        icon = label == "+" ? "Increase" : "Decrease";
        label.clear();
      } else if (code == DuplicatePart || code == DeletePart)
        icon = code == DuplicatePart ? "Duplicate" : "Delete";
      else if (hasIcon(label))
        icon = label;
    }
    if (c.width(label) + 24 > w && !label.empty())
      icon.clear();
    if (!icon.empty() && label.empty()) {
      drawIcon(c, icon, x + (w - 16) / 2, y + 5, active ? p.accent : p.text);
      buttons.push_back({{x, y, w, 26}, code});
      return;
    }
    int start = (w - c.width(label) - (icon.empty() ? 0 : 20)) / 2;
    auto ink = active ? p.accent : p.text;
    if (!icon.empty())
      drawIcon(c, icon, x + start, y + 5, ink);
    c.text(x + start + (icon.empty() ? 0 : 20), y + 5, label, ink);
    buttons.push_back({{x, y, w, 26}, code});
  };
  auto input = [&](int px, int py, int w, string text, int index) {
    bool active = field == index;
    if (active)
      text = number + "_";
    while (!text.empty() && c.width(text) > w - 6)
      text.erase(0, 1);
    button(px, py, w, text, Numeric + index, active);
  };
  int x = edge + 10;
  triangles = geometry().corners.size() / 3;
  c.text(x, 82, to_string(triangles) + (triangles == 1 ? " triangle" : " triangles"),
         p.text, true);
  c.text(x, 104, geometry().uv ? "Normals and UVs" : "Normals only", p.muted);
  button(x, 132, 103, "Y up to Z up", Axis, edit.swapYZ);
  button(x + 108, 132, 103, "Mirror X", Mirror, edit.mirror);
  button(x, 163, 103, "Flip normals", Flip, edit.flip);
  button(x + 108, 163, 103, "Recenter", Center, edit.center);
  button(x, 194, 42, "Half", Smaller);
  c.text(x + 54, 199, "Scale  " + value(edit.scale), p.text);
  button(x + 152, 194, 59, "Double", Larger);
  button(x, 225, 103, "Undo", Undo, false, "Undo");
  button(x + 108, 225, 103, "Redo", Redo, false, "Redo");
  button(x, 261, 74, "Animate", Animation, tab == 0);
  button(x + 77, 261, 54, "Mesh", Mesh, tab == 1);
  button(x + 134, 261, 77, "Material", Material, tab == 2);
  if (tab == 1) {
    button(x, 295, 103, "Face", FaceMode, !parts);
    button(x + 108, 295, 103, "Part", PartMode, parts);
    const char *labels[] = {"Cube",    "Plane",     "Cylinder", "Sphere",
                            "Extrude", "Subdivide", "Delete",   "Reverse"};
    for (int i = 0; i < (parts ? 4 : 8); i++)
      button(x + (i % 2) * 108, (i < 4 ? 326 : 434) + (i % 4 / 2) * 31, 103, labels[i],
             Operation + i);
    if (parts) {
      c.text(x, 407,
             part.empty()
                 ? "Select a part"
                 : to_string(std::count(part.begin(), part.end(), uint8_t(1))) +
                       " triangles selected",
             p.text, true);
      button(x, 434, 103, "Duplicate", DuplicatePart);
      button(x + 108, 434, 103, "Delete part", DeletePart);
      c.text(x, 475, "Ctrl+D duplicates a part.", p.muted);
      c.text(x, 499, "Edit dimensions below.", p.muted);
      c.text(x, 523, "Use Face to extrude.", p.muted);
    } else {
      c.text(x, 407, face < 0 ? "Select a triangle" : "Triangle " + to_string(face + 1),
             p.text, true);
      c.text(x, 503, "Double-click for a part.", p.muted);
      c.text(x, 524, "W shows triangle edges.", p.muted);
    }
  } else if (tab == 2) {
    const char *labels[] = {"Red", "Green", "Blue", "Roughness", "Metalness"};
    const char *preset[] = {"Steel", "Olive paint", "Sandstone", "Rubber"};
    for (int i = 0; i < 5; i++) {
      int y = 299 + i * 30;
      c.text(x, y + 5, labels[i], p.muted);
      button(x + 86, y, 28, "-", Tone + i * 2);
      input(x + 117, y, 63, to_string(int(std::round(edit.material[i] * 100))) + "%",
            9 + i);
      button(x + 183, y, 28, "+", Tone + i * 2 + 1);
    }
    c.text(x, 457, "Material presets", p.text, true);
    for (int i = 0; i < 4; i++)
      button(x + (i % 2) * 108, 482 + (i / 2) * 31, 103, preset[i], MaterialPreset + i);
  } else {
    auto pose = model::sample(edit, frame);
    const char *labels[] = {"East",  "North", "Height", "Yaw",
                            "Scale", "Rot X", "Rot Y"};
    for (int i = 0; i < 7; ++i) {
      int y = 296 + i * 30;
      c.text(x, y + 5, labels[i], p.muted);
      button(x + 56, y, 29, "-", Channel + 2 * i);
      input(x + 88, y, 91, value(pose[i]), i);
      button(x + 182, y, 29, "+", Channel + 2 * i + 1);
    }
    button(x, 508, 103, "Set key", Key, edit.keys.count(frame));
    button(x + 108, 508, 103, "Remove key", Remove);

    button(x, 539, 50, "Prev", Previous);
    button(x + 55, 539, 98, running ? "Pause" : "Play", Play, running);
    button(x + 158, 539, 53, "Next", Next);
  }
  if (tab == 2 && hasMaps)
    button(x, 553, 211, "Clear preview maps", ClearMaps);
  else if (tab == 2 && library.empty())
    c.text(x, 559, "Drop TGA maps to preview", p.muted);
  else if (tab != 0 && !library.empty())
    c.text(x, 559,
           to_string(index + 1) + " of " + to_string(library.size()) +
               "    PgUp   PgDn",
           p.muted);
  importedMesh(c, 0, 76, edge, height - 182, p.accent);
  box(0, height - 106, edge, 74, p.base);
  if (tab == 1 && parts) {
    if (part.empty())
      c.text(16, height - 83, "Click a part to edit its position, size and rotation.",
             p.text);
    else {
      int w = std::min(300, (edge - 24) / 3);
      constexpr const char *head[] = {"Centre (m)", "Size (m)", "Turn (degrees)"};
      for (int i = 0; i < 3; ++i) {
        int left = 12 + i * w;
        c.text(left, height - 101, head[i], p.text, true);
        int cell = (w - 6) / 3;
        for (int j = 0; j < 3; ++j) {
          int k = 3 * i + j;
          c.text(left + j * cell, height - 81, std::string(1, char('X' + j)), p.muted);
          input(left + j * cell, height - 63, cell - 3,
                k < 6 ? value(dimensions[k]) : "0", 14 + k);
        }
      }
    }
    c.text(
        12, height - 24,
        status.empty()
            ? "Local axes    Click a value and type    Enter to apply    Esc to cancel"
            : status,
        p.muted);
    return;
  }
  c.text(16, height - 99,
         "Frame " + to_string(frame) +
             (edge >= 690 ? "    " + value(double(frame) / edit.fps) + " s" : ""),
         p.text, true);
  if (tab == 0) {
    int y = height - 105;
    constexpr const char *curves[] = {"Linear", "Smooth", "Hold"};
    int start = std::min(194, edge - 496);
    button(start, y, 80, curves[edit.curve(frame)], Curve);
    button(start + 86, y, 64, "Copy", CopyKey);
    button(start + 155, y, 64, "Paste", PasteKey);
    auto stepper = [&](int pos, string label, int minus) {
      button(pos, y, 25, "-", minus);
      input(pos + 28, y, 72, label, minus == Shorten ? 7 : 8);
      button(pos + 103, y, 25, "+", minus + 1);
    };
    stepper(start + 228, "End " + to_string(edit.end), Shorten);
    stepper(start + 365, to_string(edit.fps) + " fps", Slower);
  } else
    c.text(202, height - 99, "Select a triangle in Mesh to edit its shape.", p.muted);
  int track = edge - 32, baseline = height - 48;
  box(16, baseline, track, 1, p.line);
  for (int i = 0; i <= 10; ++i) {
    int pos = 16 + i * track / 10;
    box(pos, baseline - 7, 1, 8, p.line);
    if (i == 0 || i == 10 || edit.end >= 10) {
      auto tick = to_string(edit.end * i / 10);
      c.text(std::min(edge - c.width(tick) - 4, pos - 6), baseline - 25, tick, p.muted);
    }
  }
  for (auto &key : edit.keys)
    box(13 + key.first * track / edit.end, baseline - 10, 7, 11, p.text);
  box(15 + frame * track / edit.end, baseline - 10, 3, 16, p.accent);
  c.text(12, height - 24,
         status.empty() ? "Drag to orbit    Wheel to zoom    Drag the timeline to scrub"
                        : status,
         p.muted);
}

void ModelViewer::importedMesh(Canvas &out, int x, int y, int w, int h,
                               uint32_t accent) {
  auto &shape = geometry();
  if (tab == 1)
    faces.assign(size_t(w) * h, -1);
  if (w <= 0 || h <= 0 || shape.corners.empty())
    return;
  depth.assign(size_t(w) * h, std::numeric_limits<float>::infinity());
  model::Transform tr(edit, shape.center, model::sample(edit, frame));
  auto pivot = edit.center ? model::Vec{} : shape.center;
  double scale = .86 * std::min(w, h) * zoom / (extent * edit.scale);
  constexpr double rad = .017453292519943295;
  double c = std::cos(yaw * rad), s = std::sin(yaw * rad), u = std::cos(pitch * rad),
         v = std::sin(pitch * rad);
  struct Vertex {
    double x, y, d, light;
    model::Vec normal;
  };
  auto project = [&](const model::Corner &vertex) {
    auto p = tr.point(vertex.p) - pivot;
    auto n = tr.normal(vertex.n);
    double along = s * p.x + c * p.y;
    double key = std::max(0., -.48 * n.x - .60 * n.y + .64 * n.z);
    return Vertex{w * .5 + scale * (c * p.x - s * p.y),
                  h * .5 - scale * (along * v + p.z * u), along * u - p.z * v,
                  .32 + .68 * key, n};
  };
  for (size_t i = 0; i < shape.corners.size(); i += 3) {
    const auto *f = shape.corners.data() + i;
    bool useMaps = hasMaps && !texture && f[0].uv && f[1].uv && f[2].uv;
    model::Vec tangent{}, bitangent{};
    if (useMaps && maps[1].width) {
      auto e1 = tr.rotate(f[1].p - f[0].p), e2 = tr.rotate(f[2].p - f[0].p);
      double u1 = f[1].u - f[0].u, v1 = f[1].v - f[0].v, u2 = f[2].u - f[0].u,
             v2 = f[2].v - f[0].v;
      double det = u1 * v2 - u2 * v1;
      if (std::abs(det) > 1e-10) {
        auto normalize = [&](model::Vec a) {
          return a *
                 ((det < 0 ? -1. : 1.) / std::max(1e-12, std::hypot(a.x, a.y, a.z)));
        };
        tangent = normalize(e1 * v2 - e2 * v1);
        bitangent = normalize(e2 * u1 - e1 * u2);
      }
    }
    auto a = project(f[0]), b = project(f[1]), q = project(f[2]);
    double ax = b.x - a.x, ay = b.y - a.y, bx = q.x - a.x, by = q.y - a.y;
    double area = ax * by - ay * bx;
    if (std::abs(area) < 1e-5)
      continue;
    int x0 = int(std::clamp(std::ceil(std::min({a.x, b.x, q.x})), 0., double(w)));
    int y0 = int(std::clamp(std::ceil(std::min({a.y, b.y, q.y})), 0., double(h)));
    int x1 = int(std::clamp(std::floor(std::max({a.x, b.x, q.x})), -1., double(w - 1)));
    int y1 = int(std::clamp(std::floor(std::max({a.y, b.y, q.y})), -1., double(h - 1)));
    for (int j = y0; j <= y1; ++j)
      for (int k = x0; k <= x1; ++k) {
        double p = ((k - a.x) * by - (j - a.y) * bx) / area;
        double r = ((j - a.y) * ax - (k - a.x) * ay) / area;
        double m = 1 - p - r;
        double edge = std::min({p, r, m});
        if (edge < 0)
          continue;
        float z = float(m * a.d + p * b.d + r * q.d);
        float &old = depth[size_t(j) * w + k];
        if (z >= old)
          continue;
        old = z;
        if (tab == 1)
          faces[size_t(j) * w + k] = int(i / 3);
        auto n = a.normal * m + b.normal * p + q.normal * r;
        auto material = edit.material;
        if (useMaps) {
          double tx = m * f[0].u + p * f[1].u + r * f[2].u,
                 ty = m * f[0].v + p * f[1].v + r * f[2].v;
          if (maps[0].width) {
            auto rgb = maps[0].sample(tx, ty);
            for (int channel = 0; channel < 3; channel++) {
              double linear = ((rgb >> (16 - 8 * channel)) & 255) / 255.;
              material[channel] = linear * linear;
            }
          }
          if (maps[1].width) {
            auto rgb = maps[1].sample(tx, ty);
            auto mapped = tangent * ((rgb >> 16) / 127.5 - 1) +
                          bitangent * (((rgb >> 8) & 255) / 127.5 - 1) +
                          n * ((rgb & 255) / 127.5 - 1);
            double length = std::hypot(mapped.x, mapped.y, mapped.z);
            if (length > 1e-9)
              n = mapped * (1 / length);
          }
          for (int j = 2; j < 4; ++j)
            if (maps[j].width)
              material[j + 1] = (maps[j].sample(tx, ty) & 255) / 255.;
        }
        uint32_t color = model::shade(material, n, {-s * u, -c * u, v}, flat);
        if (texture && f[0].uv && f[1].uv && f[2].uv) {
          int tx = int(std::floor((m * f[0].u + p * f[1].u + r * f[2].u) * 12));
          int ty = int(std::floor((m * f[0].v + p * f[1].v + r * f[2].v) * 12));
          color = (tx ^ ty) & 1 ? 0xe4e7d9 : 0x436f8b;
        }
        if (solo) {

          auto encode = [](double v) {
            return uint32_t(std::clamp(std::round((1 + v) * 127.5), 0., 255.));
          };
          color = (encode(n.x) << 16) | (encode(n.y) << 8) | encode(n.z);
        } else if (!flat && texture)
          color = surface::tint(0x0f1822, color,
                                float(m * a.light + p * b.light + r * q.light));
        if (tab == 1 && (parts ? (!part.empty() && part[i / 3]) : face == int(i / 3)))
          color = surface::tint(color, accent, .48f);
        if (wire && edge < .018)
          color = accent;
        out.pixels[size_t(j + y) * out.w + k + x] = color;
      }
  }
}
