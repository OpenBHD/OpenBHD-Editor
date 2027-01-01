// These tools snapshot the current in-memory mission, including unsaved edits.
// No player input, live debugger state, file writes or desktop captures.
using PreviewClock = std::chrono::steady_clock;
static string outcome(int result, int health) {
    if (result)
        return result == 1 ? "blue_win" : "red_win";
    return health > 0 ? "running" : "dead";
}

static Json traceMission(Simulation &sim, int ticks, int ssn) {
    Json samples = Json::array(), changes = Json::array(), last;
    std::vector<int> previous(sim.state().events.size());
    int omitted = 0;
    auto mask = [](const auto &flags) {
        int bits = 0;
        for (size_t i = 0; i < flags.size(); ++i)
            if (flags[i])
                bits |= 1 << i;
        return bits;
    };
    auto deadline = PreviewClock::now() + std::chrono::seconds(40);
    for (;;) {
        const auto &s = sim.state();
        for (size_t i = 0; i < s.events.size(); ++i) {
            auto &e = s.events[i];
            int phase = e.triggered ? 2 : e.latched ? 1 : 0;
            if (previous[i] == phase)
                continue;
            previous[i] = phase;
            if (changes.size() < 512)
                changes.push_back({{"seconds", s.seconds},
                                   {"event", i},
                                   {"state", phase == 2 ? "fired"
                                             : phase    ? "pending"
                                                        : "reset"}});
            else
                ++omitted;
        }
        Json sample = {{"health", s.health},
                       {"carrier", s.carrier},
                       {"fired", s.fired},
                       {"unsupported", s.unsupported},
                       {"result", outcome(s.result, s.health)},
                       {"objectiveMasks",
                        {{"visible", mask(s.visible)},
                         {"complete", mask(s.completed)},
                         {"failed", mask(s.failed)}}}};
        auto watched = ssn ? sim.watch(ssn) : std::nullopt;
        if (ssn) {
            check(watched.has_value());
            auto &w = *watched;
            sample["watched"] = {{"alive", w.alive}, {"health", w.health},
                                 {"team", w.team},   {"group", w.group},
                                 {"route", w.route}, {"waypoint", w.waypoint}};
        }
        bool done = s.ended || s.tick == ticks;
        if (done || s.tick % 20 == 0 || sample != last) {
            last = sample;
            sample["seconds"] = s.seconds;
            sample["position"] = {s.x, s.y, s.z};
            if (watched)
                sample["watched"]["position"] = {watched->x, watched->y, watched->z};
            samples.push_back(std::move(sample));
        }
        if (done)
            break;
        check(PreviewClock::now() < deadline);
        sim.step(1);
    }
    return {{"ssn", ssn ? Json(ssn) : Json(nullptr)},
            {"samples", samples},
            {"changes", changes},
            {"omitted", omitted}};
}

static Json distribution(std::vector<double> data) {
    if (data.empty())
        return nullptr;
    std::sort(data.begin(), data.end());
    size_t n = data.size();
    auto q = [&](size_t percent) { return data[(n * percent - 1) / 100]; };
    return {{"min", data.front()},
            {"p05", q(5)},
            {"median", (data[n / 2] + data[(n - 1) / 2]) / 2},
            {"mean", std::accumulate(data.begin(), data.end(), 0.) / n},
            {"p95", q(95)},
            {"p99", q(99)},
            {"max", data.back()}};
}

static Json nearbyGeometry(const bhd::Session &s) {
    const auto &world = *s.scene.world();
    struct Group {
        size_t count = 0, triangles = 0;
        double distance = 151;
        int ssn = 0;
    };
    std::map<int, Group> groups;
    size_t nearby = 0;
    for (const auto &obj : world.objects) {
        if (!obj.visible || !obj.mesh || size_t(obj.object) >= s.scene.positions().size())
            continue;
        auto d = obj.position - bhd::Vertex{s.player.x, s.player.y, s.player.z};
        double metres = std::sqrt(dot(d, d));
        if (metres > 150)
            continue;
        auto &o = s.scene.positions()[obj.object];
        auto &g = groups[o.type];
        ++g.count;
        g.triangles += obj.mesh->size();
        nearby += obj.mesh->size();
        if (metres < g.distance) {
            g.distance = metres;
            g.ssn = o.id;
        }
    }
    Json top = Json::array();
    for (auto &[type, g] : groups) {
        editor::Object item{};
        item.type = type;
        top.push_back({{"type", type},
                       {"name", editor::modelName(item)},
                       {"ssn", g.ssn},
                       {"metres", g.distance},
                       {"count", g.count},
                       {"triangles", g.triangles}});
    }
    std::stable_sort(top.begin(), top.end(),
                     [](const Json &a, const Json &b) { return a["triangles"] > b["triangles"]; });
    if (top.size() > 5)
        top.erase(top.begin() + 5, top.end());
    return {{"instances", world.objects.size()},
            {"triangles", world.triangles},
            {"nearbyTriangles", nearby},
            {"radius", 150},
            {"groups", top}};
}

static Json benchmarkMission(const Json &args, const fs::path &game, const string &base,
                             const editor::Document &doc, const string &script,
                             const std::vector<uint8_t> &land, int start) {
    int w = args.value("width", 640), h = args.value("height", 360),
        frames = args.value("frames", 60), warmup = args.value("warmup", 5),
        skip = args.value("skip", 0);
    bool enhanced = args.value("enhanced", false);
    auto ms = [](auto a, auto b) {
        return std::chrono::duration<double, std::milli>(b - a).count();
    };
    auto began = PreviewClock::now();
    auto mission = Simulation::snapshot(game, base, doc, script, land, start);
    auto read = PreviewClock::now();
    auto terrain = bhd::loadTerrain(game, mission);
    auto ground = PreviewClock::now();
    bhd::Session s;
    s.begin(game, mission, terrain, enhanced);
    auto ready = PreviewClock::now();
    bhd::Hud hud(game / "localres.pff", s.rifle.profile);
    auto loaded = PreviewClock::now();
    Json result = {{"loadMs",
                    {{"mission", ms(began, read)},
                     {"terrain", ms(read, ground)},
                     {"scene", ms(ground, ready)},
                     {"hud", ms(ready, loaded)},
                     {"total", ms(began, loaded)}}},
                   {"settings",
                    {{"start", start},
                     {"width", w},
                     {"height", h},
                     {"frames", frames},
                     {"warmup", warmup},
                     {"skip", skip},
                     {"enhanced", enhanced}}},
                   {"landBytes", land.size()},
                   {"waterMetres", terrain.water},
                   {"actors", s.scene.actorCount()}};
    auto &p = s.player;
    const auto &events = s.scene.missionEvents();
    Json trace = Json::array();
    std::map<string, std::vector<double>> metrics;
    std::vector<double> totals;
    std::vector<uint32_t> pixels(size_t(w) * h);
    int skipped = 0, warmed = 0;
    for (int i = 0; i < skip + warmup + frames && !s.ended(); ++i) {
        auto t0 = PreviewClock::now();
        check(t0 - began < std::chrono::seconds(90));
        s.apply(terrain, s.input(bhd::Action::Frame, .05));
        if (i < skip) {
            ++skipped;
            continue;
        }
        auto t1 = PreviewClock::now();
        bhd::DrawTimes draw;
        double pitch = s.rifle.angle(s.pitch);
        s.scene.draw(terrain, p, pitch, s.rifle.zoom(), w, h, pixels.data(),
                     s.rifle.reload / bhd::Rifle::reloadTime, false, nullptr, &draw);
        auto t2 = PreviewClock::now();
        hud.draw(pixels.data(), w, h, mission, p, terrain, s.rifle, s.scene.status,
                 &s.scene.positions(), s.scene.waypoint(), s.scene.world(),
                 s.scene.gunPrompt(p, pitch), s.scene.friendlyInSight(terrain, p, pitch));
        auto t3 = PreviewClock::now();
        if (i < skip + warmup) {
            ++warmed;
            continue;
        }
        auto record = [&](const char *key, double n) {
            metrics[key].push_back(n);
            return n;
        };
        double other = ms(t1, t2) - draw.setup - draw.ground - draw.geometry - draw.occlusion -
                       draw.water - draw.effects;
        Json passes = {{"setup", record("setup", draw.setup)},
                       {"ground", record("ground", draw.ground)},
                       {"geometry", record("geometry", draw.geometry)},
                       {"occlusion", record("occlusion", draw.occlusion)},
                       {"water", record("water", draw.water)},
                       {"effects", record("effects", draw.effects)},
                       {"foreground", record("foreground", std::max(0., other))}};
        totals.push_back(ms(t0, t3));
        trace.push_back({{"frame", trace.size() + 1},
                         {"seconds", (i + 1) * .05},
                         {"position", {p.x, p.y, p.z}},
                         {"health", p.health},
                         {"events", events.fired},
                         {"simulation", record("simulation", ms(t0, t1))},
                         {"render", record("render", ms(t1, t2))},
                         {"hud", record("hud", ms(t2, t3))},
                         {"passes", passes},
                         {"total", totals.back()}});
    }
    result.update(Json{{"trace", trace},
                       {"skipped", skipped},
                       {"warmed", warmed},
                       {"measured", totals.size()},
                       {"result", outcome(int(events.result), p.health)},
                       {"health", p.health},
                       {"fired", events.fired},
                       {"unsupported", events.unsupported},
                       {"position", {p.x, p.y, p.z}},
                       {"geometry", nearbyGeometry(s)},
                       {"frameMs", distribution(totals)},
                       {"meanFps", nullptr},
                       {"low1Fps", nullptr}});
    for (auto &[name, data] : metrics)
        result[name == "simulation" || name == "render" || name == "hud" ? "stagesMs" : "passesMs"]
              [name] = distribution(data);
    for (int fps : {30, 60, 90, 120, 144}) {
        double limit = 1000. / fps;
        int count = 0, longest = 0, run = 0;
        for (double v : totals) {
            if (v > limit) {
                ++count;
                longest = std::max(longest, ++run);
            } else
                run = 0;
        }
        result["budgets"].push_back(
            {{"fps", fps}, {"limitMs", limit}, {"over", count}, {"longestRun", longest}});
    }
    auto &hotspots = result["hotspots"] = Json::array();
    auto &advice = result["advice"] = Json::array();
    if (int(totals.size()) < frames)
        advice.push_back("Mission ended before the requested frame count.");
    if (events.unsupported)
        advice.push_back("Inspect unsupported events before comparing mission timings.");
    if (!totals.empty()) {
        std::sort(totals.rbegin(), totals.rend());
        size_t slow = (totals.size() + 99) / 100;
        double sum = std::accumulate(totals.begin(), totals.end(), 0.);
        if (sum > 0) {
            for (const char *stage : {"simulation", "render", "hud"}) {
                double mean = result["stagesMs"][stage]["mean"];
                hotspots.push_back({{"stage", stage},
                                    {"meanMs", mean},
                                    {"percent", 100 * mean * totals.size() / sum}});
            }
            std::stable_sort(hotspots.begin(), hotspots.end(), [](const Json &a, const Json &b) {
                return a["meanMs"] > b["meanMs"];
            });
            if (totals.size() <= 100)
                advice.push_back("The 1% low uses only the slowest frame. Measure more than 100 "
                                 "frames for a larger sample.");
            result["meanFps"] = 1000. * totals.size() / sum;
            result["low1Fps"] =
                1000. * slow / std::accumulate(totals.begin(), totals.begin() + slow, 0.);
        }
    }
    std::stable_sort(trace.begin(), trace.end(),
                     [](const Json &a, const Json &b) { return a["total"] > b["total"]; });
    if (trace.size() > 5)
        trace.erase(trace.begin() + 5, trace.end());
    result["slowest"] = std::move(trace);
    return result;
}

static Json previewTool(const string &name, const Json &args, const fs::path &game,
                        const string &code, const editor::Document &doc, const string &script,
                        const std::vector<uint8_t> &land, int revision) {
    int start = args.value("start", 1);
    Json result;
    if (name == "benchmark")
        result = benchmarkMission(args, game, code, doc, script, land, start);
    else {
        Simulation sim;
        sim.begin(game, code, doc, script, land, start);
        int ticks = args.value("seconds", 5) * 20;
#if SDL_VERSION_ATLEAST(3, 4, 0)
        if (name == "playtest_capture") {
            sim.step(ticks);
            return pngFrame({960, 540, sim.capture()});
        }
#endif
        result = traceMission(sim, ticks, args.value("ssn", 0));
    }
    result.update(Json{{"code", code},
                       {"revision", revision},
                       {"step", .05},
                       {"input", "neutral"},
                       {"start", start}});
    return {{"type", "text"}, {"text", result.dump()}};
}
