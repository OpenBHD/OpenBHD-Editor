#include "workspace.hpp"
#include "interface.hpp"
#include "atomic.hpp"
#include <sstream>
#include <iomanip>

Workspace::Workspace(const Editor &e)
    : width(e.preferredSide), swap(e.swapSections), grid(e.gridIndex),
      snapIndex(e.snapIndex), snap(e.snap), right(e.panelRight), hidden(e.panelHidden),
      corner(e.mapCorner), mini(e.mapShown), gridFold(e.gridCollapsed),
      showFold(e.showCollapsed), split(e.view.split), horizontal(e.view.horizontal),
      ratio(e.view.splitRatio), miniSize(e.view.miniSize), reverse(e.view.reverse),
      dual(e.view.dual) {}
void Workspace::apply(Editor &e) const {
  e.preferredSide = width;
  e.swapSections = swap;
  e.gridIndex = grid;
  e.snapIndex = snapIndex;
  e.snap = snap;
  e.panelRight = right;
  e.panelHidden = hidden;
  e.mapCorner = e.view.mapCorner = corner;
  e.mapShown = e.view.minimap = mini;
  e.gridCollapsed = gridFold;
  e.showCollapsed = showFold;
  e.view.split = split;
  e.view.horizontal = horizontal;
  e.view.splitRatio = ratio;
  e.view.miniSize = miniSize;
  e.view.reverse = reverse;
  e.view.dual = dual;
}
string Workspace::encode() const {
  std::ostringstream s;
  s.imbue(std::locale::classic());
  s << width << ' ' << swap << ' ' << grid << ' ' << snapIndex << ' ' << snap << ' '
    << right << ' ' << hidden << ' ' << corner << ' ' << mini << ' ' << gridFold << ' '
    << showFold << ' ' << split << ' ' << horizontal << ' ' << std::setprecision(17)
    << ratio << ' ' << miniSize << ' ' << reverse << ' ' << dual;
  return s.str();
}
std::optional<Workspace> Workspace::parse(const string &line, bool legacy) {
  std::istringstream f(line);
  f.imbue(std::locale::classic());
  Workspace a;
  if (!(f >> a.width >> a.swap >> a.grid >> a.snapIndex >> a.snap) || a.width < 252 ||
      a.width > 500 || a.grid < 0 || a.grid >= 9 || a.snapIndex < 0 || a.snapIndex >= 9)
    return {};
  if (legacy && (f >> std::ws).eof())
    return a;
  if (!(f >> a.right >> a.hidden >> a.corner >> a.mini >> a.gridFold >> a.showFold) ||
      a.corner < 0 || a.corner >= 4)
    return {};
  if (legacy && (f >> std::ws).eof())
    return a;
  if (!(f >> a.split >> a.horizontal >> a.ratio >> a.miniSize >> a.reverse >> a.dual) ||
      !(a.ratio >= .1 && a.ratio <= .9) || a.miniSize < 96 || a.miniSize > 360 ||
      !(f >> std::ws).eof())
    return {};
  return a;
}
void Editor::readLayout() {
  if (prefs.empty())
    return;
  const auto file = prefs.parent_path() / "layout.txt";
  std::error_code ec;
  if (!fs::is_regular_file(fs::symlink_status(file, ec)) ||
      fs::file_size(file, ec) > 4096)
    return;
  std::ifstream f(file);
  string line;
  if (!std::getline(f, line))
    return;
  auto state = Workspace::parse(line, true);
  if (!state)
    return;
  state->apply(*this);
  workspace.saved = {};
  for (auto &entry : workspace.saved)
    if (std::getline(f, line))
      entry = Workspace::parse(line);
}
void Editor::writeLayout() { layoutPending = true; }
void Editor::flushLayout() {
  if (!layoutPending || prefs.empty())
    return;
  string data =
      (workspace.visible ? workspace.previous : Workspace(*this)).encode() + "\n";
  for (const auto &entry : workspace.saved)
    data += (entry ? entry->encode() : "-") + "\n";
  try {
    writeAtomic(prefs.parent_path() / "layout.txt", data);
    layoutPending = false;
  } catch (const std::exception &) {
    notice = "Layout changed for this session only";
  }
}
