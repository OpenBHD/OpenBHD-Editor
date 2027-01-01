#include "platform.hpp"
#include <algorithm>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>

namespace {
struct Typeface {
  HDC dc = CreateCompatibleDC(nullptr);
  HFONT font;
  HGDIOBJ old;
  explicit Typeface(bool bold) {
    font = CreateFontW(-13, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, 0, 0, 0,
                       DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                       ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    old = SelectObject(dc, font);
    SetTextColor(dc, RGB(255, 255, 255));
    SetBkColor(dc, 0);
  }
  ~Typeface() {
    SelectObject(dc, old);
    DeleteObject(font);
    DeleteDC(dc);
  }
};
HDC context(bool bold) {
  static Typeface regular(false), heavy(true);
  return bold ? heavy.dc : regular.dc;
}
std::wstring wide(const std::string &s) {
  int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
  if (n <= 1)
    return {};
  std::wstring result(n, 0);
  MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, result.data(), n);
  result.pop_back();
  return result;
}
} // namespace
#else
#include <fontconfig/fontconfig.h>
#include <ft2build.h>
#include FT_FREETYPE_H
namespace {
struct Face {
  FT_Library library{};
  FT_Face face{};
  explicit Face(bool bold) {
    auto pattern = FcNameParse(reinterpret_cast<const FcChar8 *>(
        bold ? "Liberation Sans:weight=bold" : "Liberation Sans"));
    if (!pattern)
      return;
    FcConfigSubstitute(nullptr, pattern, FcMatchPattern);
    FcDefaultSubstitute(pattern);
    FcResult result;
    auto match = FcFontMatch(nullptr, pattern, &result);
    FcPatternDestroy(pattern);
    if (!match)
      return;
    FcChar8 *path = nullptr;
    if (FcPatternGetString(match, FC_FILE, 0, &path) == FcResultMatch &&
        !FT_Init_FreeType(&library) &&
        !FT_New_Face(library, reinterpret_cast<const char *>(path), 0, &face))
      FT_Set_Pixel_Sizes(face, 0, 13);
    FcPatternDestroy(match);
  }
  ~Face() {
    if (face)
      FT_Done_Face(face);
    if (library)
      FT_Done_FreeType(library);
  }
};
struct FontConfig {
  FontConfig() {
    if (!FcInit())
      throw std::runtime_error("Cannot initialize Fontconfig");
  }
  ~FontConfig() { FcFini(); }
};
FT_Face context(bool bold) {
  // Reverse destruction order keeps Fontconfig alive until both faces close.
  static FontConfig config;
  static Face regular(false), heavy(true);
  auto face = bold ? heavy.face : regular.face;
  if (!face)
    throw std::runtime_error("Install a sans serif TrueType font");
  return face;
}
} // namespace
#endif

static void blend(Canvas &c, int x, int y, uint32_t rgb, unsigned a) {
  if (x < 0 || y < 0 || x >= c.w || y >= c.h || !a)
    return;
  auto &dst = c.pixels[size_t(y) * c.w + x];
  auto channel = [&](unsigned shift) {
    return ((((rgb >> shift) & 255) * a + ((dst >> shift) & 255) * (255 - a) +
             127) /
            255)
           << shift;
  };
  dst = channel(16) | channel(8) | channel(0);
}
int Canvas::width(const std::string &s, bool bold) {
#ifdef _WIN32
  auto value = wide(s);
  SIZE extent{};
  GetTextExtentPoint32W(context(bold), value.data(), int(value.size()),
                        &extent);
  return extent.cx;
#else
  auto face = context(bold);
  int total = 0;
  const char *p = s.c_str();
  while (*p)
    if (!FT_Load_Char(face, SDL_StepUTF8(&p, nullptr), FT_LOAD_DEFAULT))
      total += face->glyph->advance.x >> 6;
  return total;
#endif
}

void Canvas::text(int x, int y, const std::string &s, uint32_t rgb, bool bold) {
  if (x >= w || y >= h || y < -24 || s.empty())
    return;
#ifdef _WIN32
  auto dc = context(bold);
  int cols = std::min(w, width(s, bold) + 2);
  if (cols <= 0)
    return;
  BITMAPINFO info{};
  info.bmiHeader = {
      sizeof(BITMAPINFOHEADER), cols, -20, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
  void *data = nullptr;
  auto bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &data, nullptr, 0);
  if (!bitmap)
    return;
  auto previous = SelectObject(dc, bitmap);
  auto value = wide(s);
  RECT area{0, 0, cols, 20};
  ExtTextOutW(dc, 0, 0, ETO_OPAQUE, &area, value.data(), UINT(value.size()),
              nullptr);
  GdiFlush();
  for (int j = 0; j < 20; ++j)
    for (int i = 0; i < cols; ++i)
      blend(*this, x + i, y + j, rgb,
            static_cast<uint32_t *>(data)[j * cols + i] & 255);
  SelectObject(dc, previous);
  DeleteObject(bitmap);
#else
  auto face = context(bold);
  const char *p = s.c_str();
  while (*p && x < w) {
    if (FT_Load_Char(face, SDL_StepUTF8(&p, nullptr),
                     FT_LOAD_RENDER | FT_LOAD_NO_BITMAP))
      continue;
    auto g = face->glyph;
    auto &b = g->bitmap;
    if (b.pixel_mode == FT_PIXEL_MODE_GRAY)
      for (int j = 0; j < int(b.rows); ++j)
        for (int i = 0; i < int(b.width); ++i)
          blend(*this, x + g->bitmap_left + i, y + 13 - g->bitmap_top + j, rgb,
                b.buffer[j * b.pitch + i]);
    x += g->advance.x >> 6;
  }
#endif
}
