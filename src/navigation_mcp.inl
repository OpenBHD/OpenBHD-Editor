// Included in the MCP handler after Json and schema helpers are in scope.
template <class Add, class Number>
void navigationTools(Add add, Number number, bool writing) {
  auto index = number(0, 32766), byte = number(0, 255),
       coordinate = number(-32768, 32767, "number");
  if (!writing) {
    add("navigation_inspect",
        "Page through AIN nodes with exact metadata bytes, outgoing links and optional "
        "zone filter.",
        {{"start", index}, {"count", number(1, 64)}, {"zone", byte}});
    return;
  }
  add("navigation_node",
      "Edit a node or append at the node count. Appending needs x, y, z. Radius uses "
      "metres.",
      {{"index", index},
       {"x", coordinate},
       {"y", coordinate},
       {"z", coordinate},
       {"control", byte},
       {"zone", byte},
       {"radius", number(0, 15, "number")},
       {"meta13", byte},
       {"meta16", byte},
       {"meta17", byte},
       {"meta18", byte}},
      {"index"});
  add("navigation_generate",
      "Fill a square zone or grow a connected seed from a terrain point. Reach in "
      "metres, at most 45 steps.",
      {{"mode", {{"type", "string"}, {"enum", {"seed", "square"}}}},
       {"zone", byte},
       {"x", coordinate},
       {"y", coordinate},
       {"reach", number(1, 512, "number")},
       {"step", number(1, 32, "number")}},
      {"mode", "zone", "x", "y", "reach", "step"});
  add("navigation_fill",
      "Generate nodes within a zero-based mission area using terrain height.",
      {{"index", index}, {"zone", byte}, {"step", number(1, 32, "number")}},
      {"index", "zone", "step"});
  add("navigation_graph",
      "Edit connections, remove a node or undo a navigation operation. Link and "
      "rebuild require distance in metres.",
      {{"action",
        {{"type", "string"},
         {"enum",
          {"repair", "link", "rebuild", "connect", "unlink", "remove", "undo",
           "redo"}}}},
       {"distance", number(1, 100, "number")},
       {"index", index},
       {"other", index}},
      {"action"});
}
Json navigationCall(Navigation &nav, View &view, const editor::Document &doc,
                    const string &name, const Json &args) {
  Json result = Json::object();
  if (name == "navigation_inspect") {
    const auto &graph = nav.graph();
    int i = args.value("start", 0), zone = args.value("zone", -1),
        remaining = args.value("count", 16);
    auto &rows = result["nodes"];
    rows = Json::array();
    for (; i < int(graph.nodes.size()) && remaining > 0; ++i) {
      const auto &n = graph.nodes.at(i);
      if (zone >= 0 && n.meta[2] != zone)
        continue;
      rows.push_back({{"index", i},
                      {"x", n.x},
                      {"y", n.y},
                      {"z", n.z},
                      {"zone", n.meta[2]},
                      {"control", n.meta[0]},
                      {"radius", n.meta[3] / 16.},
                      {"metadata", n.meta},
                      {"links", std::vector<uint16_t>(n.links.begin(),
                                                      n.links.begin() + n.count)}});
      --remaining;
    }
    if (i < int(graph.nodes.size()))
      result["next"] = i;
    if (zone >= 0)
      result["zoneData"] = graph.zones.at(zone);
  } else if (name == "navigation_fill") {
    result["added"] =
        nav.fill(view, doc, args.at("index"), args.at("step"), args.at("zone"));
  } else if (name == "navigation_generate") {
    result["added"] =
        nav.generate(view, doc, {args.at("x"), args.at("y"), 0}, args.at("reach"),
                     args.at("step"), args.at("mode") == "square", args.at("zone"));
  } else if (name == "navigation_node") {
    auto g = nav.graph();
    size_t i = args.at("index");
    if (i == g.nodes.size()) {
      Navigation::Node n;
      n.x = args.at("x");
      n.y = args.at("y");
      n.z = args.at("z");
      g.nodes.push_back(n);
    }
    auto &n = g.nodes.at(i);
    n.x = args.value("x", n.x);
    n.y = args.value("y", n.y);
    n.z = args.value("z", n.z);
    int k = 0;
    for (auto key :
         {"control", "meta13", "zone", "radius", "meta16", "meta17", "meta18"}) {
      if (args.contains(key))
        n.meta[k] = uint8_t(std::round(args.at(key).get<double>() * (k == 3 ? 16 : 1)));
      ++k;
    }
    nav.replace(std::move(g));
    result["index"] = i;
  } else if (name == "navigation_graph") {
    string action = args.at("action");
    if (action == "undo")
      result["changed"] = nav.undo();
    else if (action == "redo")
      result["changed"] = nav.redo();
    else if (action == "link" || action == "rebuild")
      result["pairs"] = nav.link(view, doc, args.at("distance"), action == "rebuild");
    else {
      auto g = nav.graph();
      if (action == "repair")
        result["repaired"] = g.repair();
      else if (action == "remove")
        g.erase(args.at("index"));
      else if (action == "connect")
        result["changed"] = g.connect(args.at("index"), args.at("other"));
      else if (action == "unlink")
        g.unlink(args.at("index"), args.at("other"));
      else
        throw std::runtime_error("Unknown navigation action");
      nav.replace(std::move(g));
    }
  } else
    throw std::runtime_error("Unknown navigation tool");
  result["total"] = nav.graph().nodes.size();
  result["dirty"] = nav.dirty();
  return result;
}
