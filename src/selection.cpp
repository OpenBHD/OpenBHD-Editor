#include "catalogue.hpp"
#include "interface.hpp"
#include <set>
static string fold(string s) {
  for (auto &c : s)
    if (c >= 'A' && c <= 'Z')
      c += 32;
  return s;
}
void Editor::objectList(int y, int bottom) {
  rect(8, y, side - 22, 26, searching ? p.active : p.field);
  label(14, y + 5,
        query.empty() && !searching ? "Find model, type or SSN"
                                    : query + (searching ? "_" : ""),
        p.muted, false, side - 36);
  hits.push_back({{8, y, side - 22, 26}, [this] { searching = true; }});
  y += 31;
  rect(8, y, side - 22, bottom - y - 10, p.field);
  std::set<int> types;
  const auto needle = fold(query);
  const auto &rows = library ? librarySource().objects() : doc.objects();
  int count = 0;
  for (int i = 0; i < int(rows.size()); ++i) {
    auto &o = rows[i];
    string name = editor::modelName(o);
    string title = library ? name : "#" + to_string(o.id) + "    " + name;
    if (!query.empty() && fold(title + " " + o.model + " " + to_string(o.type) +
                               " " + to_string(o.id))
                                  .find(needle) == string::npos)
      continue;
    if (library && !types.insert(o.type).second)
      continue;
    if (count++ < scroll || y + 24 > bottom - 8)
      continue;
    button(8, y, side - 23, 24, title, "row" + to_string(i),
           library ? i == placing
                   : i == sel || std::find(group.begin(), group.end(), i) !=
                                     group.end(),
           true, true);
    y += 24;
  }
  scroll = std::min(scroll, std::max(0, count - 1));
}
void Editor::select(int row, bool extend) {
  if (!extend) {
    sel = row;
    group.clear();
    return;
  }
  if (group.empty() && selected())
    group.push_back(sel);
  auto it = std::find(group.begin(), group.end(), row);
  if (it != group.end())
    group.erase(it);
  else if (group.size() < 256)
    group.push_back(row);
  sel = group.empty() ? -1 : int(group.back());
}
void Editor::pickGroup() {
  std::set<size_t> picked;
  for (int y = std::max(bar, std::min(downY, my));
       y <= std::min(height - 28, std::max(downY, my)); y++)
    for (int x = std::max(side, std::min(downX, mx));
         x <= std::min(width - 4, std::max(downX, mx)); x++) {
      int id = view.pick(x, y);
      if (id >= 0)
        picked.insert(id);
      if (picked.size() > 256) {
        notice = "Select at most 256 objects";
        return;
      }
    }
  group.assign(picked.begin(), picked.end());
  sel = group.empty() ? -1 : int(group.front());
  list = false;
}
