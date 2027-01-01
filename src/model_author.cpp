#include "icons.hpp"
#include "interface.hpp"
#include "model.hpp"
#include "surface.hpp"
#include <cstdio>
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
  Channel
};
constexpr int side = 232, lastFrame = 200;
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
  model::writeObj(file, imported, edit);
  saved = edit.revision;
  status = "Exported geometry, UVs, normals and rigid keys.";
}
void ModelViewer::remember() {
  if (undo.size() >= 50)
    undo.erase(undo.begin());
  undo.push_back(edit);
  redo.clear();
  edit.revision = ++serial;
}
void ModelViewer::tick() {
  if (!running)
    return;
  frame = frame >= lastFrame ? 0 : frame + 1;
}
void ModelViewer::seek(int n) {
  running = false;
  frame = std::clamp(n, 0, lastFrame);
}
void ModelViewer::modify(int cmd) {
  status.clear();
  if (cmd == Play) {
    running = !running;
    return;
  }
  running = false;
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
    break;
  case Key:
    edit.keys[frame] = pose;
    break;
  default: {
    int channel = (cmd - Channel) / 2;
    double sign = (cmd - Channel) % 2 ? 1 : -1;
    double step = channel == 4   ? .05
                  : channel == 3 ? 5.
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
    else if (e.key.key == SDLK_K)
      modify(Key);
    else if (e.key.key == SDLK_DELETE)
      modify(Remove);
  }
  auto at = [&](int x) {
    seek(
        int(std::round((x - 16) * double(lastFrame) / std::max(1, width - side - 32))));
  };
  if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) {
    SDL_Point pt{int(e.button.x), int(e.button.y)};
    if (pt.x >= 8 && pt.x < width - side - 8 && pt.y >= height - 75 &&
        pt.y <= height - 35) {
      scrub = true;
      at(pt.x);
      return;
    }
    for (auto &b : buttons)
      if (SDL_PointInRect(&pt, &b.r))
        return modify(b.code);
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
    int start = (w - c.width(label) - (icon.empty() ? 0 : 20)) / 2;
    auto ink = active ? p.accent : p.text;
    if (!icon.empty())
      drawIcon(c, icon, x + start, y + 5, ink);
    c.text(x + start + (icon.empty() ? 0 : 20), y + 5, label, ink);
    buttons.push_back({{x, y, w, 26}, code});
  };
  int x = edge + 10;
  c.text(x, 82, to_string(triangles) + (triangles == 1 ? " triangle" : " triangles"),
         p.text, true);
  c.text(x, 104, imported.uv ? "Normals and UVs" : "Normals only", p.muted);
  button(x, 132, 103, "Y up to Z up", Axis, edit.swapYZ);
  button(x + 108, 132, 103, "Mirror X", Mirror, edit.mirror);
  button(x, 163, 103, "Flip normals", Flip, edit.flip);
  button(x + 108, 163, 103, "Recenter", Center, edit.center);
  button(x, 194, 42, "Half", Smaller);
  c.text(x + 54, 199, "Scale  " + value(edit.scale), p.text);
  button(x + 152, 194, 59, "Double", Larger);
  button(x, 225, 103, "Undo", Undo, false, "Undo");
  button(x + 108, 225, 103, "Redo", Redo, false, "Redo");
  c.text(x, 269, "Rigid animation", p.text, true);
  auto pose = model::sample(edit, frame);
  const char *labels[] = {"East", "North", "Height", "Yaw", "Scale"};
  for (int i = 0; i < 5; ++i) {
    int y = 296 + i * 30;
    c.text(x, y + 5, labels[i], p.muted);
    button(x + 56, y, 29, "-", Channel + 2 * i);
    c.text(x + 93, y + 5, value(pose[i]), p.text);
    button(x + 182, y, 29, "+", Channel + 2 * i + 1);
  }
  button(x, 454, 103, "Set key", Key, edit.keys.count(frame));
  button(x + 108, 454, 103, "Remove key", Remove);
  c.text(x, 493,
         to_string(edit.keys.size()) +
             (edit.keys.size() == 1 ? " key    20 fps" : " keys    20 fps"),
         p.muted);
  button(x, 518, 50, "Prev", Previous);
  button(x + 55, 518, 98, running ? "Pause" : "Play", Play, running);
  button(x + 158, 518, 53, "Next", Next);
  importedMesh(c, 0, 76, edge, height - 182, p.accent);
  box(0, height - 106, edge, 74, p.base);
  c.text(16, height - 99,
         "Frame " + to_string(frame) + "    " + value(frame * .05) + " s", p.text,
         true);
  c.text(202, height - 99, "Space plays    K sets a key    Delete removes it", p.muted);
  int track = edge - 32, baseline = height - 48;
  box(16, baseline, track, 1, p.line);
  for (int i = 0; i <= 10; ++i) {
    int pos = 16 + i * track / 10;
    box(pos, baseline - 7, 1, 8, p.line);
    c.text(pos - 6, baseline - 25, to_string(i), p.muted);
  }
  for (auto &key : edit.keys)
    box(13 + key.first * track / lastFrame, baseline - 10, 7, 11, p.text);
  box(15 + frame * track / lastFrame, baseline - 27, 3, 33, p.accent);
  c.text(12, height - 24,
         status.empty() ? "Drag to orbit    Wheel to zoom    Drag the timeline to "
                          "scrub    Channel changes set a key"
                        : status,
         p.muted);
}

void ModelViewer::importedMesh(Canvas &out, int x, int y, int w, int h,
                               uint32_t accent) {
  if (w <= 0 || h <= 0 || imported.corners.empty())
    return;
  depth.assign(size_t(w) * h, std::numeric_limits<float>::infinity());
  model::Transform tr(edit, imported.center, model::sample(edit, frame));
  auto pivot = edit.center ? model::Vec{} : imported.center;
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
  for (size_t i = 0; i < imported.corners.size(); i += 3) {
    const auto *f = imported.corners.data() + i;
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
        uint32_t color = 0xd2d5d9;
        if (texture && f[0].uv && f[1].uv && f[2].uv) {
          int tx = int(std::floor((m * f[0].u + p * f[1].u + r * f[2].u) * 12));
          int ty = int(std::floor((m * f[0].v + p * f[1].v + r * f[2].v) * 12));
          color = (tx ^ ty) & 1 ? 0xe4e7d9 : 0x436f8b;
        }
        if (solo) {
          auto n = a.normal * m + b.normal * p + q.normal * r;
          auto encode = [](double v) {
            return uint32_t(std::clamp(std::round((1 + v) * 127.5), 0., 255.));
          };
          color = (encode(n.x) << 16) | (encode(n.y) << 8) | encode(n.z);
        } else if (!flat)
          color = surface::tint(0x0f1822, color,
                                float(m * a.light + p * b.light + r * q.light));
        if (wire && edge < .018)
          color = accent;
        out.pixels[size_t(j + y) * out.w + k + x] = color;
      }
  }
}
