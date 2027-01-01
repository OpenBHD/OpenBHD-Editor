// Live layout requests never write preferences or change the mission.
template <class Add, class Number>
void viewportTools(Add add, Number number, bool live, const Json &idx, const Json &pos,
                   const Json &angle) {
  Json camera = {{"index", idx},
                 {"x", pos},
                 {"y", pos},
                 {"z", pos},
                 {"yaw", angle},
                 {"pitch", number(4, 85, "number")},
                 {"distance", number(3, 500, "number")},
                 {"top", {{"type", "boolean"}}}};
  Json capture = Json::object();
  if (live) {
    const Json flag = {{"type", "boolean"}};
    const Json pane = {{"type", "string"}, {"enum", {"main", "second"}}};
    camera["pane"] = pane;
    capture["pane"] = pane;
    add("viewport_layout",
        "Inspect or adjust the live view. Select dual before using the second camera.",
        {{"mode", {{"type", "string"}, {"enum", {"single", "map", "dual"}}}},
         {"horizontal", flag},
         {"reverse", flag},
         {"percent", number(10, 90)},
         {"minimap", flag},
         {"corner", number(0, 3)},
         {"size", number(96, 360)},
         {"swap", flag}});
  }
  add("viewport_camera", "Read or move a camera. Select an object by index.", camera);
#if SDL_VERSION_ATLEAST(3, 4, 0)
  if (live)
    add("editor_capture",
        "Capture the last displayed editor frame, including its controls.",
        Json::object());
  add("viewport_capture", "Render a single camera as a 960 by 540 PNG.", capture);
#endif
}
Json viewportLayout(Editor &app, const Json &args) {
  auto &v = app.view;
  auto mode =
      args.value("mode", string(v.split ? (v.dual ? "dual" : "map") : "single"));
  bool swap = args.value("swap", false);
  check(!swap || mode == "dual");
  v.split = mode != "single";
  v.dual = mode == "dual";
  v.horizontal = args.value("horizontal", v.horizontal);
  v.reverse = args.value("reverse", v.reverse);
  if (args.contains("percent"))
    v.splitRatio = args.at("percent").get<int>() * .01;
  v.miniSize = args.value("size", v.miniSize);
  v.mapCorner = app.mapCorner = args.value("corner", app.mapCorner);
  if (args.contains("minimap"))
    v.minimap = app.mapShown = args.at("minimap").get<bool>();
  if (swap)
    v.swapCameras();
  return {{"mode", mode},         {"horizontal", v.horizontal},
          {"reverse", v.reverse}, {"percent", int(std::round(v.splitRatio * 100))},
          {"minimap", v.minimap}, {"corner", v.mapCorner},
          {"size", v.miniSize}};
}
View &sessionCamera(View &view, const Json &args) {
  if (args.value("pane", string("main")) == "main")
    return view;
  auto *second = view.secondCamera();
  check(second != nullptr);
  return *second;
}
