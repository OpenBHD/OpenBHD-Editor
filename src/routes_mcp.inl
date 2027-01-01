template <class Add, class Number>
void routesTools(Add add, Number number, bool writing) {
  if (!writing) {
    add("route_inspect",
        "List route counts or inspect a route's ordered waypoints, actor count and "
        "loop setting.",
        {{"route", number(1, 124)}});
    return;
  }
  auto index = number(0, 1000000);
  add("route_settings",
      "Set waypoint radius in metres and loop flag for the entire route.",
      {{"index", index}, {"radius", number(0, 65535)}, {"loop", {{"type", "boolean"}}}},
      {"index", "radius", "loop"});
  add("route_arrival",
      "Add first-arrival speed in km/h for an actor SSN or group. Zero stops. A wait "
      "pauses before setting a positive speed.",
      {{"index", index},
       {"group", {{"type", "boolean"}}},
       {"target", number(1, 65535)},
       {"speed", number(0, 300)},
       {"wait", number(0, 511)}},
      {"index", "group", "target", "speed"});
}
Json routesCall(editor::Document &doc, const string &name, const Json &args) {
  if (name == "route_settings") {
    doc.routeSettings(args.at("index").get<size_t>(), args.at("radius").get<int>(),
                      args.at("loop").get<bool>());
    return {{"index", args.at("index")},
            {"loop", args.at("loop")},
            {"radius", args.at("radius")}};
  }
  if (name == "route_arrival") {
    int start = doc.events();
    doc.arrivalSpeed(args.at("index").get<size_t>(), args.at("group").get<bool>(),
                     args.at("target").get<int>(), args.at("speed").get<int>(),
                     args.value("wait", 0));
    return {{"firstEvent", start}, {"added", doc.events() - start}};
  }
  int route = args.value("route", 0);
  std::array<int, 125> points{}, actors{};
  std::vector<size_t> indices;
  auto &all = doc.objects();
  for (size_t i = 0; i < all.size(); ++i) {
    auto &o = all[i];
    if (o.route < 1 || o.route > 124)
      continue;
    if (o.type == 6005 && o.partition == 2) {
      ++points[o.route];
      if (o.route == route && indices.size() < 32)
        indices.push_back(i);
    } else if (o.partition != 2)
      ++actors[o.route];
  }
  Json rows = Json::array();
  if (!route) {
    for (int i = 1; i <= 124; ++i)
      if (points[i] || actors[i])
        rows.push_back({{"route", i}, {"points", points[i]}, {"actors", actors[i]}});
    return {{"routes", rows}};
  }
  std::stable_sort(indices.begin(), indices.end(),
                   [&](auto a, auto b) { return all[a].waypoint < all[b].waypoint; });
  for (auto i : indices) {
    auto &o = all[i];
    rows.push_back({{"index", i},
                    {"ssn", o.id},
                    {"number", o.waypoint},
                    {"x", o.x},
                    {"y", o.y},
                    {"z", o.z},
                    {"radius", doc.property(i, editor::Property::Radius)}});
  }
  return {{"route", route},
          {"loop", doc.routeLoops(route)},
          {"actors", actors[route]},
          {"points", rows},
          {"total", points[route]}};
}
