#include "catalogue.hpp"
#include "interface.hpp"
#include "icons.hpp"
#include <set>
static string fold(string s) {
  for (auto &c : s)
    if (c >= 'A' && c <= 'Z')
      c += 32;
  return s;
}
namespace {
struct Filter {
  const char *name, *icon;
};
constexpr Filter filters[] = {
    {"All objects", "Objects"},  {"Units", "People"},
    {"Vehicles", "Vehicles"},    {"Other objects", "Buildings"},
    {"Waypoints", "Navigation"}, {"Player starts", "Solo start"}};
int kind(const editor::Object &o) {
  if (o.type == 6001)
    return 5;
  if (o.type == 6005)
    return 4;
  return o.partition == 0 ? 2 : o.partition == 3 ? 1 : 3;
}
struct Branch {
  string name;
  std::vector<int> children;
  bool expanded = false;
};
} // namespace
void Editor::objectList(int y, int bottom) {
  int origin = panelOrigin();
  int x = origin + 10, w = side - 24;
  bool tree = objectTree && !library;
  const auto &rows = library ? librarySource().objects() : doc.objects();
  auto active = [&](int i) {
    return library ? i == placing
                   : i == sel || std::find(group.begin(), group.end(), size_t(i)) !=
                                     group.end();
  };
  // Build indices only. Offscreen rows do not need buttons or text layout.
  auto needle = fold(query);
  std::set<int> types;
  std::vector<int> items;
  std::map<std::pair<int, int>, Branch> branches;
  int count = 0;
  for (int i = 0; i < int(rows.size()); ++i) {
    const auto &o = rows[i];
    if (category && category != kind(o))
      continue;
    if (!needle.empty() &&
        fold(editor::modelName(o) + " " + o.model + " #" + to_string(o.id) + " " +
             to_string(o.type) + " group " + to_string(o.group))
                .find(needle) == string::npos)
      continue;
    if (library && !types.insert(o.type).second)
      continue;
    ++count;
    if (!tree)
      items.push_back(i);
    else {
      auto &node = branches[{o.partition, o.type}];
      if (node.children.empty())
        node.name = editor::modelName(o);
      node.children.push_back(i);
      if (active(i))
        node.expanded = true;
    }
  }
  std::vector<Branch *> headings;
  for (auto &pair : branches) {
    auto &node = pair.second;
    auto at = treeBranches.find(pair.first);
    node.expanded = at == treeBranches.end()
                        ? node.expanded || (!needle.empty() && branches.size() < 8)
                        : at->second;
    headings.push_back(&node);
  }
  std::stable_sort(headings.begin(), headings.end(), [&](const auto *a, const auto *b) {
    auto &left = rows[a->children.front()], &right = rows[b->children.front()];
    return std::tie(left.partition, a->name) < std::tie(right.partition, b->name);
  });
  // Negative row IDs represent group headings, never document references.
  for (int i = 0; i < int(headings.size()); ++i) {
    auto &node = *headings[i];
    items.push_back(-1 - i);
    if (node.expanded)
      items.insert(items.end(), node.children.begin(), node.children.end());
  }

  rect(x, y, w, 26, p.field);
  frame(x, y, w, 26, true);
  drawIcon(*c, "Find", x + 6, y + 5, searching ? p.accent : p.muted);
  label(x + 27, y + 5,
        query.empty() && !searching ? "Name, group, type or SSN"
                                    : query + (searching ? "_" : ""),
        query.empty() && !searching ? p.muted : p.text, false, w - 53);
  hits.push_back({{x, y, w, 26}, [this] { searching = true; }});
  if (!query.empty()) {
    drawIcon(*c, "Close", x + w - 22, y + 5, p.text);
    hits.push_back({{x + w - 25, y, 25, 26}, [this] {
                      query.clear();
                      scroll = 0;
                      treeBranches.clear();
                      searching = true;
                    }});
  }
  y += 30;
  int tabs = library ? w : w - 57;
  for (int i = 0; i < 6; ++i) {
    int a = x + i * tabs / 6, b = x + (i + 1) * tabs / 6 - 1;
    SDL_Rect box{a, y, b - a, 25};
    rect(a, y, b - a, 25, category == i ? p.active : p.panel);
    frame(a, y, b - a, 25, category == i);
    drawIcon(*c, filters[i].icon, (a + b) / 2 - 8, y + 4,
             category == i ? p.accent : p.text);
    hints.push_back({box, filters[i].name});
    hits.push_back({box, [this, i] {
                      category = i;
                      scroll = 0;
                      treeBranches.clear();
                    }});
  }
  if (!library) {
    int a = x + w - 53;
    rect(a, y, 53, 25, tree ? p.active : p.panel);
    frame(a, y, 53, 25, tree);
    label(a + (53 - c->width("Tree")) / 2, y + 5, "Tree", tree ? p.accent : p.text);
    SDL_Rect box{a, y, 53, 25};
    hints.push_back({box, "Group by model type"});
    hits.push_back({box, [this] {
                      objectTree = !objectTree;
                      scroll = 0;
                      revealObject = true;
                      treeBranches.clear();
                    }});
  }
  y += 29;
  auto countText = to_string(count) + (library ? " types" : "");
  int end = x + w - c->width(countText) - 2;
  label(x + 1, y, filters[category].name, p.text, true, end - x - 9);
  label(end, y, countText, p.muted);
  y += 20;
  int h = bottom - y - 8, rh = classic() ? 20 : 23;
  int page = std::max(0, (h - 4) / rh);
  treeMaxScroll = std::max(0, int(items.size()) - page);
  if (revealObject && sel >= 0 && !library) {
    auto at = std::find(items.begin(), items.end(), sel);
    if (at != items.end())
      scroll = int(at - items.begin()) - page / 2;
  }
  revealObject = false;
  scroll = std::clamp(scroll, 0, treeMaxScroll);
  if (!page)
    return;
  rect(x, y, w, h, p.field);
  frame(x, y, w, h, true);
  if (items.empty())
    label(x + 9, y + 7, "No matching objects", p.muted);
  if (treeMaxScroll) {
    int track = h - 4, thumb = std::max(16, track * page / int(items.size()));
    int pos = int(int64_t(track - thumb) * scroll / treeMaxScroll);
    rect(x + w - 14, y + 2, 12, track, p.base);
    rect(x + w - 13, y + 2 + pos, 10, thumb, p.line);
    frame(x + w - 13, y + 2 + pos, 10, thumb, false);
    hits.push_back({{x + w - 14, y + 2, 12, track}, [this, y, thumb, track] {
                      scroll =
                          std::clamp(int(int64_t(my - y - 2 - thumb / 2) *
                                         treeMaxScroll / std::max(1, track - thumb)),
                                     0, treeMaxScroll);
                    }});
    w -= 12;
  }
  for (int at = scroll; at < std::min(int(items.size()), scroll + page); ++at) {
    int i = items[at], t = y + 2 + (at - scroll) * rh, cy = t + (rh - 16) / 2;
    auto *node = i < 0 ? headings[-1 - i] : nullptr;
    if (node)
      i = node->children.front();
    const auto &o = rows[i];
    SDL_Rect box{x + 2, t, w - 4, rh};
    bool chosen = !node && active(i);
    uint32_t ink = chosen && classic() ? 0xffffff : p.text;
    uint32_t icon = !classic()       ? p.accent
                    : chosen         ? ink
                    : o.type == 6001 ? (theme == 4 ? 0x008000 : 0x99d79a)
                                     : (theme == 4 ? 0x70642e : 0xe1ce83);
    if (chosen)
      rect(x + 2, t, w - 4, rh,
           classic() ? (theme == 4 ? 0x000080 : 0x21548c) : p.active);
    int left = x + 7;
    if (node) {
      drawIcon(*c, node->expanded ? "Decrease" : "Increase", left, cy, p.text);
      left += 19;
      auto key = std::make_pair(o.partition, o.type);
      hints.push_back(
          {box, "Type " + to_string(o.type) + "    Shift-click to add this group"});
      hits.push_back({box, [this, key, open = node->expanded, ids = node->children] {
                        if (!(SDL_GetModState() & SDL_KMOD_SHIFT)) {
                          treeBranches[key] = !open;
                          return;
                        }
                        auto next = group;
                        if (next.empty() && selected())
                          next.push_back(sel);
                        for (int id : ids) {
                          if (std::find(next.begin(), next.end(), id) != next.end())
                            continue;
                          if (next.size() >= 256) {
                            notice = "Select at most 256 objects";
                            return;
                          }
                          next.push_back(id);
                        }
                        group = std::move(next);
                        sel = int(group.back());
                        treeBranches[key] = true;
                      }});
    } else {
      auto hint = editor::modelName(o) + "    Type " + to_string(o.type);
      if (!o.model.empty() && o.model != "null")
        hint += "    " + o.model;
      hints.push_back({box, hint});
      hits.push_back({box, [this, i] {
                        if (library && doubleClick) {
                          placing = -1;
                          try {
                            model.open(view, librarySource(), i);
                            modeling = true;
                            notice.clear();
                          } catch (const std::runtime_error &error) {
                            notice = error.what();
                          }
                          return;
                        }
                        action("row" + to_string(i));
                        if (!library && doubleClick)
                          list = false;
                      }});
    }
    if (tree && !node) {
      left += 19;
      rect(left, cy + 1, 14, 14, p.field);
      frame(left, cy + 1, 14, 14, true);
      if (chosen)
        drawIcon(*c, "Checked", left - 1, cy, p.accent);
      hits.push_back({{left - 3, t, 20, rh}, [this, i] { select(i, true); }});
      left += 21;
    } else {
      drawIcon(*c,
               o.partition == 2 && kind(o) == 3 ? "Mission markers"
                                                : filters[kind(o)].icon,
               left, cy, icon);
      left += 21;
    }
    string title = node   ? node->name
                   : tree ? "Group " + to_string(o.group)
                          : editor::modelName(o);
    bool generic = title == "Type " + to_string(o.type);
    if (generic && o.type == 6088) {
      title = "Destination";
      generic = false;
    }
    if (node && !generic)
      title += " (" + to_string(o.type) + ")";
    string key = node      ? "[" + to_string(node->children.size()) + "]"
                 : library ? (generic ? "" : to_string(o.type))
                           : "#" + to_string(o.id);
    int right = x + w - 7 - c->width(key);
    label(left, cy, title, ink, false, right - left - 6);
    label(right, cy, key, chosen ? ink : p.muted);
  }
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
    for (int x = std::max(viewportLeft(), std::min(downX, mx));
         x <= std::min(viewportRight() - 1, std::max(downX, mx)); x++) {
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
