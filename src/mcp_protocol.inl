// Both command-line and interactive sessions share the same JSON-RPC dispatcher.
struct Protocol {
    Session &s;
    Editor &app;
    Json list;
    size_t generation;
    bool started = false;
    explicit Protocol(Session &session)
        : s(session), app(s.app), list(tools(!s.workspace.empty(), app.liveMcp)),
          generation(app.generation) {}
    string exchange(const char *line, [[maybe_unused]] const Canvas *frame = nullptr,
                    bool busy = false) {
        Json reply = {{"jsonrpc", "2.0"}, {"id", nullptr}};
        auto fail = [&](int n, string msg) { reply["error"] = {{"code", n}, {"message", msg}}; };
        try {
            auto req = Json::parse(
                line,
                [](int depth, Json::parse_event_t, Json &) {
                    if (depth > 32)
                        throw std::runtime_error("Excess nesting");
                    return true;
                },
                false);
            if (req.is_discarded())
                fail(-32700, "Parse error");
            else if (!req.is_object() || req.value("jsonrpc", Json()) != "2.0" ||
                     !req["method"].is_string())
                fail(-32600, "Invalid request");
            else if (!req.contains("id"))
                return {};
            else if (!req["id"].is_string() && !req["id"].is_number_integer())
                fail(-32600, "Invalid request ID");
            else {
                reply["id"] = req["id"];
                string method = req["method"];
                if (method == "initialize") {
                    started = true;
                    reply["result"] = {
                        {"protocolVersion", "2025-06-18"},
                        {"capabilities", {{"tools", Json::object()}}},
                        {"serverInfo", {{"name", "openbhd-editor"}, {"version", "0.2.0"}}}};
                } else if (method == "ping")
                    reply["result"] = Json::object();
                else if (!started)
                    fail(-32600, "Initialize first");
                else if (method == "tools/list")
                    reply["result"] = {{"tools", list}};
                else if (method == "tools/call") {
                    auto &params = req.at("params");
                    string name = params.at("name");
                    auto args = params.value("arguments", Json::object());
                    auto tool = std::find_if(list.begin(), list.end(),
                                             [&](auto &t) { return t["name"] == name; });
                    if (tool == list.end() || !valid((*tool)["inputSchema"], args))
                        fail(-32602, "Invalid tool or arguments");
                    else if (app.generation != generation)
                        fail(-32001, "The user changed missions. Reconnect to continue.");
                    else if (busy)
                        fail(-32002, "Finish the file dialog before continuing.");
                    else {
                        const bool writing =
                            !tool->at("annotations").at("readOnlyHint").get<bool>();
                        const bool moves = name == "viewport_focus" || name == "viewport_camera" || name == "viewport_layout";
                        if ((writing || moves) &&
                            (app.field >= 0 || app.drag || app.mapDrag || app.splitting || app.resizing || app.pan || app.rotate || app.boxing || app.eventPanel ||
                             app.markerDialog || app.markerPlacing || app.areaPanel ||
                             app.choosing || app.scripting || app.creating ||
                             app.findPanel || app.atlas.visible() || app.routeEditor.visible() || app.play.visible() || app.modManager.visible() || app.workspace.visible || app.missionPanel.open || app.toolbarConfig.visible() || app.profile.running() || app.paint.visible() || app.audio ||
                             app.texture || app.modeling || app.sceneTools.visible() ||
                             app.debugger.visible() || app.versions.visible() ||
                             app.cinema.visible() || app.navigation.visible() || app.weather.visible())) {
                            fail(-32002, "Finish the active tool before changing the scene.");
                        } else {
                            Json content;
#if SDL_VERSION_ATLEAST(3, 4, 0)
                            if (name == "editor_capture") {
                                check(frame && frame->pixels.size() <= 9000000);
                                content = pngFrame(*frame);
                            } else
#endif
                                content = s.call(name, args, app.base);
                            if (writing || moves) {
                                generation = app.generation;
                                if (writing || name == "viewport_focus" || args.contains("index")) {
                                    if (name != "mission_starts")
                                        app.group.clear();
                                    app.placing = -1;
                                }
                                if (name == "object_copy" && app.selected()) {
                                    app.copyX = app.object().x;
                                    app.copyY = app.object().y;
                                }
                                app.title();
                            }
                            reply["result"] = {{"content", Json::array({std::move(content)})}};
                        }
                    }
                } else
                    fail(-32601, "Method not found");
            }
        } catch (const std::exception &) {
            fail(-32602, "Invalid parameters or unavailable preview");
        }
        return reply.dump();
    }
};
