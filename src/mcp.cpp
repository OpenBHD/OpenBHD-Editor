#include "mcp.hpp"
#include "mod_project.hpp"
#include <iostream>
#ifndef OPENBHD_MCP
int runMcp(const std::filesystem::path &, const std::string &, const std::filesystem::path &,
           bool) {
    std::cerr << "Rebuild the editor with MCP enabled.\n";
    return 2;
}
#else
#ifdef OPENBHD_ENGINE
#include "simulation.hpp"
#include "session.hpp"
#include "hud.hpp"
#include <chrono>
#include <numeric>
#endif
#include "atomic.hpp"
#include "catalogue.hpp"
#include "campaign.hpp"
#include "document.hpp"
#include "interface.hpp"
#include "live.hpp"
#include "platform.hpp"
#include "view.hpp"
#include "wac.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <nlohmann/json.hpp>
#include <set>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
namespace {
using Json = nlohmann::json;
using std::string;

#if SDL_VERSION_ATLEAST(3, 4, 0)
string encode(const unsigned char *data, size_t length) {
    static constexpr char digits[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    string out;
    out.reserve((length + 2) / 3 * 4);
    for (size_t i = 0; i < length; i += 3) {
        unsigned v = data[i] << 16;
        if (i + 1 < length)
            v |= data[i + 1] << 8;
        if (i + 2 < length)
            v |= data[i + 2];
        out.push_back(digits[v >> 18]);
        out.push_back(digits[(v >> 12) & 63]);
        out.push_back(i + 1 < length ? digits[(v >> 6) & 63] : '=');
        out.push_back(i + 2 < length ? digits[v & 63] : '=');
    }
    return out;
}

Json pngFrame(Canvas c) {
    if (c.w < 1 || c.h < 1 || c.pixels.size() > 9000000)
        throw std::runtime_error("Capture exceeds 9 megapixels");
    for (auto &pixel : c.pixels)
        pixel |= 0xff000000;
    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface(
        SDL_CreateSurfaceFrom(c.w, c.h, SDL_PIXELFORMAT_ARGB8888, c.pixels.data(), 4 * c.w),
        SDL_DestroySurface);
    std::vector<unsigned char> png(c.pixels.size() * 5 + 65536);
    std::unique_ptr<SDL_IOStream, decltype(&SDL_CloseIO)> stream(
        SDL_IOFromMem(png.data(), png.size()), SDL_CloseIO);
    if (!surface || !stream || !SDL_SavePNG_IO(surface.get(), stream.get(), false))
        throw std::runtime_error("PNG encoding failed");
    auto length = SDL_TellIO(stream.get());
    if (length <= 0 || size_t(length) > png.size())
        throw std::runtime_error("Invalid PNG size");
    return {
        {"type", "image"}, {"mimeType", "image/png"}, {"data", encode(png.data(), size_t(length))}};
}

#endif
namespace fs = std::filesystem;
const std::map<string, editor::Property> fields = {
    {"team", editor::Property::Team},
    {"stance", editor::Property::Stance},
    {"group", editor::Property::Group},
    {"route", editor::Property::Route},
    {"waypoint", editor::Property::Waypoint},
    {"radius", editor::Property::Radius},
    {"alert", editor::Property::Alert},
    {"fov", editor::Property::Fov},
    {"attackDistance", editor::Property::AttackDistance},
    {"advancement", editor::Property::Advancement},
    {"attributes", editor::Property::Attributes},
    {"removeIfMore", editor::Property::RemoveIfMore},
    {"removeIfLess", editor::Property::RemoveIfLess}};
#include "navigation_mcp.inl"
#include "cinema_mcp.inl"
#include "assets_mcp.inl"
void check(bool);
#include "mod_mcp.inl"
Json tools(bool edit, bool live) {
    Json result = Json::array();
    bool writing = false;
    auto add = [&](string name, string description, Json properties,
                   std::vector<string> required = {}) {
        result.push_back({{"name", name},
                          {"description", description},
                          {"annotations", {{"readOnlyHint", !writing}, {"openWorldHint", false}}},
                          {"inputSchema",
                           {{"type", "object"},
                            {"properties", properties},
                            {"required", required},
                            {"additionalProperties", false}}}});
    };
    auto number = [](int64_t a, int64_t b, string type = "integer") {
        return Json{{"type", type}, {"minimum", a}, {"maximum", b}};
    };
    const auto idx = number(0, 1000000), pos = number(-99999, 99999, "number"),
               angle = number(-360, 360, "number");
    const Json target = {{"index", idx}, {"ssn", number(0, 65535)}};
    const Json page = {{"offset", idx},
                       {"limit", number(1, 100)},
                       {"type", number(0, 65535)},
                       {"group", number(0, 255)},
                       {"route", number(0, 255)}};
#ifdef OPENBHD_ENGINE
    Json probe = {{"start", number(1, 4)}, {"seconds", number(0, 30)}};
#if SDL_VERSION_ATLEAST(3, 4, 0)
    add("playtest_capture",
        "First-person PNG from an isolated playtest. Default 5 seconds, neutral input.", probe);
#endif
    probe["ssn"] = number(1, 65535);
    add("mission_trace",
        "Trace objectives, event transitions, health, vehicle and optional watched SSN. Default 5 "
        "seconds, neutral input.",
        probe);
    add("benchmark",
        "Time engine simulation, scene passes and HUD on a private copy. Skip and warmup are "
        "counts of 50 ms ticks.",
        {{"start", number(1, 4)},
         {"width", number(320, 1280)},
         {"height", number(180, 720)},
         {"frames", number(10, 300)},
         {"warmup", number(0, 30)},
         {"skip", number(0, 600)},
         {"enhanced", {{"type", "boolean"}}}});
#endif
    add("library_list", "List available mission templates by source index.",
        {{"offset", idx}, {"limit", number(1, 100)}, {"search", {{"type", "string"}}}});
    add("area_inspect", "Read an area record. Coordinates are signed 16.16 fixed point.",
        {{"index", idx}}, {"index"});
    add("mission_inspect", "Read the loaded mission title and counts.", Json::object());
    navigationTools(add,number,false);
    cinemaTools(add, number, false);
    add("environment_inspect","Read sky preset, fog distance and available skies.",Json::object());
    add("editor_status", "Session permissions, selection and history.", Json::object());
    add("mission_objects", "Page through filtered objects by zero-based index.", page);
    add("object_list", "List objects with optional type, group and route filters.", page);
    add("object_inspect", "Pass one index or unique ssn to inspect all object properties.", target);
    add("event_inspect", "Read one event and its trigger and action records.", {{"index", idx}},
        {"index"});
    add("script_read", "Read WAC text, preserving line endings. One-based start line.",
        {{"start", number(1, 1048577)}, {"count", number(1, 500)}});
    add("terrain_inspect", "Read water height and visible surface elevation in metres.",
        {{"x", pos}, {"y", pos}}, {"x", "y"});
    add("mission_validate", "Check starts, serials and missing patrol routes. No simulation.", Json::object());
    add("viewport_focus", "Select and focus by index or unique ssn.", target);
    add("viewport_camera", "Adjust this session's camera. Select an object by index.",
        {{"index", idx},
         {"x", pos},
         {"y", pos},
         {"z", pos},
         {"yaw", angle},
         {"pitch", number(4, 85, "number")},
         {"distance", number(3, 500, "number")},
         {"top", {{"type", "boolean"}}}});
#if SDL_VERSION_ATLEAST(3, 4, 0)
    if (live)
        add("editor_capture", "Capture the last displayed editor frame, including its controls.",
            Json::object());
    add("viewport_capture", "Render the session camera as a 960 by 540 PNG.", Json::object());
#endif
    if (edit) {
        if (!live) {assetTools(add,number,writing);modTools(add,number,writing);}
        writing = true;
        if (!live) {assetTools(add,number,writing);modTools(add,number,writing);}
        navigationTools(add,number,true);
        cinemaTools(add,number,true);
        add("environment_set","Set the mission sky and fog distance in metres. Zero inherits the preset.",{{"preset",{{"type","string"},{"enum",editor::Document::environments()}}},{"fog",number(0,65535)}},{"preset","fog"});
        const Json code = {{"type", "string"}, {"pattern", "^(BH|TS)[0-9]{2}$"}};
        add("mission_open", "Open an installed mission. Refuses to discard edits.",
            {{"code", code}}, {"code"});
        add("mission_new", "Use an installed map with a single start and empty script.",
            {{"code", code}, {"title", {{"type", "string"}, {"maxLength", 31}}}},
            {"code", "title"});
        add("mission_settings", "Update mission header fields and player count in one undo step.",
            {{"title", {{"type","string"},{"maxLength",31}}},
             {"environment", {{"type","string"},{"enum",editor::Document::environments()}}},
             {"fog", number(0,65535)}, {"saveLimit", number(0,9)},
             {"starts",number(1,4)}, {"reverse",{{"type","boolean"}}},
             {"zoom",{{"type","number"},{"minimum",0},{"maximum",.99999}}}});
        add("mission_starts", "Set one to four player starts.",
            {{"count", number(1, 4)}, {"spacing", number(1, 20, "number")}}, {"count"});
        add("marker_place",
            "Place a player start, route waypoint or numbered destination. Supply slot, route or "
            "number for the selected kind.",
            {{"kind", {{"type", "string"}, {"enum", {"spawn", "waypoint", "destination"}}}},
             {"x", pos},
             {"y", pos},
             {"z", pos},
             {"heading", number(-360, 360)},
             {"slot", number(1, 4)},
             {"route", number(1, 124)},
             {"radius", number(1, 65535)},
             {"loop", {{"type", "boolean"}}},
             {"number", number(1, 255)},
             {"effect", {{"type", "string"}, {"maxLength", 31}}}},
            {"kind", "x", "y", "z"});
        add("area_update", "Replace one raw area or append at the current count.",
            {{"index", idx},
             {"record",
              {{"type", "array"},
               {"minItems", 8},
               {"maxItems", 8},
               {"items", number(INT32_MIN, INT32_MAX)}}}},
            {"index", "record"});
        add("object_place",
            "Place a library template at world coordinates. Omit z to use ground height.",
            {{"index", idx}, {"x", pos}, {"y", pos}, {"z", pos}}, {"index", "x", "y"});
        add("terrain_paint", "Paint one color stroke using a packed 24-bit RGB value.",
            {{"x", pos},
             {"y", pos},
             {"radius", number(1, 32)},
             {"color", number(0, 0xffffff)},
             {"strength", number(0, 1, "number")}},
            {"x", "y", "radius", "color"});
        add("script_replace",
            "Replace in-memory Latin-1 WAC. Read first and pass the current revision.",
            {{"text", {{"type", "string"}, {"maxLength", 65536}}}, {"revision", idx}},
            {"text", "revision"});
        add("terrain_sculpt", "Change terrain height with a radial brush. Distances are metres.",
            {{"x", pos},
             {"y", pos},
             {"radius", number(1, 64, "number")},
             {"delta", number(-256, 256, "number")}},
            {"x", "y", "radius", "delta"});
        add("water_set", "Set water elevation in metres.", {{"height", number(0, 256, "number")}},
            {"height"});
        add("terrain_undo", "Undo one water or terrain change.", Json::object());
        add("terrain_redo", "Redo one water or terrain change.", Json::object());
        auto update = target;
        update.update(Json{{"x", pos}, {"y", pos}, {"z", pos}, {"heading", angle}});
        add("object_update",
            "Edit a transform by index or unique ssn. Supply at least one coordinate or heading.",
            update);
        Json names = Json::array();
        for (auto &field : fields)
            names.push_back(field.first);
        auto prop = target;
        prop["property"] = {{"type", "string"}, {"enum", names}};
        prop["value"] = number(INT16_MIN, UINT32_MAX);
        add("object_property",
            "Change one assignment or property by index or unique ssn. Check type and bounds.",
            prop, {"property", "value"});
        Json offsets = {{"dx", pos}, {"dy", pos}, {"dz", pos}};
        auto duplicate = target;
        duplicate.update(offsets);
        add("object_duplicate", "Copy an object with an offset. Default is two metres east.",
            duplicate);
        add("object_delete",
            "Remove one object by index or unique ssn. Check event references before saving.",
            target);
        add("object_copy", "Copy an object into the session clipboard.", target);
        add("object_paste", "Paste the copied object with an offset. Default is two metres east.",
            offsets);
        add("history_undo", "Undo one edit and clear the selection.", Json::object());
        add("history_redo", "Redo one edit and clear the selection.", Json::object());
        auto records = Json{{"type", "array"},
                            {"maxItems", 255},
                            {"items",
                             {{"type", "array"},
                              {"minItems", 8},
                              {"maxItems", 8},
                              {"items", number(INT32_MIN, INT32_MAX)}}}};
        add("event_update",
            "Change event fields. Lists replace all rows. Use index equal to event count to "
            "append. Times are BMS ticks.",
            {{"index", idx},
             {"flags", number(0, 2)},
             {"interval", number(0, UINT32_MAX)},
             {"delay", number(0, UINT32_MAX)},
             {"actions", records},
             {"triggers", records}},
            {"index"});
        add("mission_save", "Save to a new named subfolder. Existing copies are never overwritten.",
            {{"name", {{"type", "string"}, {"pattern", "^[a-zA-Z0-9_-]{1,48}$"}}}}, {"name"});
    }
    // A session can opt into just the tool families its client needs.
    // Filtering happens before dispatch so omitted operations stay unavailable.
    if(auto groups=std::getenv("OPENBHD_MCP_TOOLS");groups&&*groups){
        string selected=string(",")+groups+",";
        Json reduced=Json::array();
        for(auto &tool:result){
            string key=tool.at("name");
            if(key=="editor_status" || selected.find(","+key.substr(0,key.find('_'))+",")!=string::npos)
                reduced.push_back(std::move(tool));
        }
        return reduced;
    }
    return result;
}

void check(bool ok) {
    if (!ok)
        throw std::runtime_error("Invalid MCP operation");
}

fs::path destination(const fs::path &game, const fs::path &workspace) {
    auto root = fs::canonical(game);
    auto folder = fs::canonical(workspace);
    check(fs::is_directory(folder));
    for (auto p = folder;; p = p.parent_path()) {
        check(!fs::equivalent(p, root));
        if (p == p.root_path())
            break;
    }
    return folder;
}

#ifdef OPENBHD_ENGINE
#include "mcp_simulation.inl"
#endif

struct Session {
    ProjectSession project;
    Editor &app;
    editor::Document &doc;
    View &view;
    int &selected;
    fs::path game, workspace;
    string script;
    explicit Session(Editor &editor)
        : app(editor), doc(editor.doc), view(editor.view), selected(editor.sel) {}
    void syncScript() {
        app.ensureScript();
        if (script != app.script.content()) {
            script = app.script.content();
            ++revision;
        }
    }
    int revision = 0;
    Json readScript(int start, int count) const {
        size_t begin = 0;
        for (int i = 1; i < start; ++i) {
            auto pos = script.find('\n', begin);
            check(pos != string::npos);
            begin = pos + 1;
        }
        size_t end = begin;
        int lines = 0;
        while (end < script.size() && lines < count) {
            auto pos = script.find('\n', end);
            end = pos == string::npos ? script.size() : pos + 1;
            ++lines;
        }
        return {{"start", start},
                {"count", lines},
                {"more", end < script.size()},
                {"revision", revision},
                {"text", wac::utf8(script.substr(begin, end - begin))}};
    }
    size_t index(const Json &args) const {
        check(args.contains("index") != args.contains("ssn"));
        const auto &rows = doc.objects();
        if (args.contains("index")) {
            size_t i = args.at("index");
            check(i < rows.size());
            return i;
        }
        size_t found = rows.size();
        for (size_t i = 0; i < rows.size(); i++)
            if (rows[i].id == args.at("ssn")) {
                check(found == rows.size());
                found = i;
            }
        check(found < rows.size());
        return found;
    }
    Json object(size_t i, bool detailed = false) const {
        auto &o = doc.objects().at(i);
        Json data = {{"index", i},
                     {"ssn", o.id},
                     {"type", o.type},
                     {"model", editor::modelName(o)},
                     {"alias", o.model},
                     {"partition", o.partition},
                     {"x", o.x},
                     {"y", o.y},
                     {"z", o.z},
                     {"pitch",o.pitch},{"heading", o.heading},
                     {"group", o.group},
                     {"route", o.route},
                     {"waypoint", o.waypoint},
                     {o.type == 6001 ? "stance" : "team", o.team}};
        if (detailed && o.type == 6088)
            data["effect"] = doc.destinationEffect(i);
        if (detailed && o.type == 6005 && o.route > 0 && o.route <= 124)
            data["loop"] = doc.routeLoops(o.route);
        if (detailed)
            for (auto &f : fields) {
                if (f.first == (o.type == 6001 ? "team" : "stance"))
                    continue;
                data[f.first] = doc.property(i, f.second);
            }
        return data;
    }
    void save(const string &code, const string &name) {
        check(!workspace.empty() && destination(game, workspace) == workspace);
        check(!name.empty() && name.size() <= 48 &&
              name.find_first_not_of(
                  "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") ==
                  string::npos);
        auto folder = workspace / name;

        check(fs::create_directory(folder));
        auto file = folder / (code + ".bms"), meta = file, wac = folder / (code + ".wac");
        meta += ".base";
        std::vector<fs::path> voices;
        bool baseWritten = false, scriptWritten = false;
        try {
            writeAtomic(meta, code);
            baseWritten = true;
            if (!script.empty()) {
                writeAtomic(wac, script);
                scriptWritten = true;
            }
            // Only export referenced local clips. Cinema validates basenames on edit
            // and decodes all copied WAVs before accepting a sequence.
            uintmax_t remaining = 64u << 20;
            for (const auto &track : app.cinema.tracks()) {
                for (const auto &shot : track) {
                    if (shot.voice.empty()) continue;
                    fs::path clip(shot.voice);
                    check(clip == clip.filename() && clip.extension() == ".wav");
                    auto source = workspace / "voices" / clip;
                    auto target = folder / "voices" / clip;
                    if (std::find(voices.begin(), voices.end(), target) != voices.end()) continue;
                    check(fs::is_directory(fs::symlink_status(source.parent_path())) &&
                          fs::is_regular_file(fs::symlink_status(source)));
                    auto size = fs::file_size(source);
                    check(size && size <= remaining && size <= (8u << 20));
                    remaining -= size;
                    if (voices.empty()) check(fs::create_directory(target.parent_path()));
                    voices.push_back(target);
                    check(fs::copy_file(source, target));
                }
            }
            view.saveLand(file);
            doc.save(file);
            app.compounds.save(file);
            app.cinema.save(file, doc.events());
            app.navigation.save(file);
            app.path = file;
            app.source = file.filename().u8string();
            app.script = Script{};
        } catch (...) {
            std::error_code ec;
            for (auto &voice : voices) fs::remove(voice, ec);
            if (!voices.empty()) fs::remove(folder / "voices", ec);
            for (auto extension : {".land", ".bms", ".compounds", ".cine", ".ain"})
                fs::remove(fs::path(file).replace_extension(extension), ec);
            if (baseWritten)
                fs::remove(meta, ec);
            if (scriptWritten)
                fs::remove(wac, ec);
            fs::remove(folder, ec);
            throw;
        }
    }
    Json call(const string &name, const Json &args, const string &code) {
        Json result;
        auto &objects = doc.objects();
        if(name.rfind("mod_",0)==0){
            check(!app.liveMcp && !workspace.empty() && destination(game,workspace)==workspace);
            return {{"type","text"},{"text",project.call(workspace,app,name,args).dump()}};
        }
        if(name.rfind("asset_",0)==0){check(!app.liveMcp && !workspace.empty() && destination(game,workspace)==workspace);return assetCall(workspace,name,args);}
        syncScript();
#ifdef OPENBHD_ENGINE
        if (name == "mission_trace" || name == "playtest_capture" || name == "benchmark") {
            if (args.contains("ssn"))
                index(args);
            return previewTool(name, args, game, code, doc, script, view.landBytes(), revision);
        }
#endif
        if(name.rfind("navigation_",0)==0) result=navigationCall(app.navigation,view,doc,name,args);
        else if(name.rfind("cinematic_",0)==0) result=cinemaCall(app.cinema,doc.events(),name,args);
        else if(name=="environment_inspect" || name=="environment_set"){
            if(name=="environment_set")doc.setEnvironment(args.at("preset"),args.at("fog"));
            result={{"preset",doc.environment()},{"fog",doc.fogDistance()}};
            if(name=="environment_inspect")result["available"]=editor::Document::environments();
        }
        else if (name == "mission_open" || name == "mission_new") {
            check(!app.dirty());
            const string next = args.at("code");
            if (name == "mission_new") {
                auto title = args.at("title").get<string>();
                check(title.find_first_not_of(" \r\n\t") != string::npos &&
                      title.find_first_of("\t\r\n") == string::npos &&
                      title.find('\0') == string::npos &&
                      wac::latin(title.c_str(), "\n").size() <= 31);
            }
            app.loadCampaign(game, next);
            if (name == "mission_new")
                app.blank(args.at("title"));
            ++revision;
            syncScript();
            result = {
                {"code", app.base}, {"objects", doc.objects().size()}, {"title", doc.title()}};
        } else if (name == "mission_settings") {
            check(!args.empty());
            auto data=doc.settings();
            const auto count=data.starts;
            data.title=args.value("title",data.title);
            data.environment=args.value("environment",data.environment);
            data.fog=args.value("fog",data.fog);
            data.saves=args.value("saveLimit",data.saves);
            data.zoom=args.value("zoom",data.zoom);
            data.reverse=args.value("reverse",data.reverse);
            data.starts=args.value("starts",count);
            doc.applySettings(data);
            if (data.starts!=count)
                selected=int(doc.starts().at(0));
            result={{"title",data.title},{"starts",data.starts},{"dirty",doc.dirty()}};
        } else if (name == "mission_starts") {
            app.setStarts(args.at("count"), args.value("spacing", 1.5));
            result = {{"starts", doc.starts()}, {"coop", doc.coop()}};
        } else if (name == "marker_place") {
            editor::Marker marker;
            const string kind = args.at("kind");
            if (args.contains("heading"))
                marker.heading = args.at("heading").get<int>();
            if (kind == "spawn") {
                marker.slot = args.at("slot");
            } else if (kind == "waypoint") {
                marker.kind = editor::Marker::Waypoint;
                marker.route = args.at("route");
                marker.radius = args.value("radius", 4);
                marker.loop = args.value("loop", false);
            } else {
                check(kind == "destination");
                marker.kind = editor::Marker::Destination;
                marker.number = args.at("number");
                auto effect = args.value("effect", string());
                check(effect.size() <= 62 && effect.find(char(0)) == string::npos &&
                      effect.find_first_of("\r\n") == string::npos);
                marker.effect = wac::latin(effect.c_str(), "\n");
            }
            auto row = app.insertMarker(marker, args.at("x"), args.at("y"), args.at("z"));
            result = object(row, true);
        } else if (name == "library_list") {
            auto needle = args.value("search", string());
            auto fold = [](string s) {
                for (auto &c : s)
                    if (c >= 'A' && c <= 'Z')
                        c += 32;
                return s;
            };
            std::set<int> seen;
            auto &templates = app.librarySource().objects();
            result = {{"objects", Json::array()}};
            size_t count = 0, offset = args.value("offset", 0), limit = args.value("limit", 50);
            for (size_t i = 0; i < templates.size(); ++i) {
                auto &o = templates[i];
                if (!seen.insert(o.type).second ||
                    fold(editor::modelName(o) + " " + o.model + " " + std::to_string(o.type))
                            .find(fold(needle)) == string::npos)
                    continue;
                if (count >= offset && count < offset + limit)
                    result["objects"].push_back({{"index", i},
                                                 {"model", editor::modelName(o)},
                                                 {"alias", o.model},
                                                 {"type", o.type}});
                ++count;
            }
            result["total"] = count;
        } else if (name == "object_place") {
            double x = args.at("x"), y = args.at("y");
            selected = int(doc.insertFrom(app.librarySource(), args.at("index"), x, y,
                                          args.value("z", view.ground(x, y))));
            result = object(selected, true);
        } else if (name == "terrain_paint") {
            Paint brush;
            brush.open(view);
            brush.mode = Paint::Color;
            brush.radius = args.at("radius");
            brush.color = args.at("color");
            brush.strength = args.value("strength", 1.);
            result = {{"changed", brush.dab(view, args.at("x"), args.at("y"))}};
        } else if (name == "area_inspect" || name == "area_update") {
            int i = args.at("index");
            if (name == "area_update")
                doc.replaceArea(i, args.at("record").get<editor::Record>());
            result = {{"index", i}, {"record", doc.area(i)}};
        } else if (name == "mission_inspect" || name == "editor_status") {
            result = {{"code", code},
                      {"title", doc.title()},
                      {"objects", objects.size()},
                      {"events", doc.events()},
                      {"areas", doc.areas()},
                      {"live", app.liveMcp},
                      {"coop", doc.coop()},
                      {"editable", !workspace.empty()},
                      {"dirty", app.dirty()},
                      {"scriptRevision", revision},
                      {"selected", selected},
                      {"canUndo", doc.canUndo()},
                      {"canRedo", doc.canRedo()},
                      {"canPaste", doc.canPaste()}};
            if(name=="mission_inspect"){
                auto info=doc.settings();
                result.update({{"starts",info.starts},{"environment",info.environment},
                               {"fog",info.fog},{"saveLimit",info.saves},
                               {"zoom",info.zoom},{"reverse",info.reverse}});
            }
        } else if (name == "script_read")
            result = readScript(args.value("start", 1), args.value("count", 100));
        else if (name == "script_replace") {
            check(!workspace.empty() && revision == args.at("revision") && revision < 1000000);
            const auto value = args.at("text").get<string>();
            check(value.find('\0') == string::npos);
            script = wac::latin(value.c_str(), script.find("\r\n") == string::npos ? "\n" : "\r\n");
            app.script.replaceAll(script);
            result = {{"revision", ++revision}, {"bytes", script.size()}};
        } else if (name == "terrain_inspect") {
            result = {{"surface", view.ground(args.at("x"), args.at("y"))}, {"water", view.water}};
        } else if (name == "terrain_sculpt" || name == "water_set" || name == "terrain_undo" ||
                   name == "terrain_redo") {
            check(!workspace.empty());
            bool changed =
                name == "terrain_sculpt"
                    ? view.brush(args.at("x"), args.at("y"), args.at("radius"), args.at("delta"))
                : name == "water_set"    ? view.setWater(args.at("height"))
                : name == "terrain_undo" ? view.undoLand()
                                         : view.redoLand();
            result = {{"changed", changed}, {"water", view.water}, {"dirty", view.landDirty()}};
        } else if (name == "mission_objects" || name == "object_list") {
            size_t begin = args.value("offset", 0), limit = args.value("limit", 50), count = 0;
            result = {{"objects", Json::array()}};
            for (size_t i = 0; i < objects.size(); i++) {
                auto &o = objects[i];
                if (o.type != args.value("type", o.type) ||
                    o.group != args.value("group", o.group) ||
                    o.route != args.value("route", o.route))
                    continue;
                if (count >= begin && count < begin + limit)
                    result["objects"].push_back(object(i));
                count++;
            }
            result["total"] = count;
        } else if (name == "object_inspect") {
            result = object(index(args), true);
        } else if (name == "event_inspect" || name == "event_update") {
            int i = args.at("index");
            auto e = i == doc.events() && name == "event_update" ? editor::EventData{}
                                                                 : doc.eventData(i);
            if (name == "event_update") {
                check(!workspace.empty() && args.size() > 1);
                e.flags = args.value("flags", e.flags);
                e.interval = args.value("interval", e.interval);
                e.delay = args.value("delay", e.delay);
                if (args.contains("triggers"))
                    args.at("triggers").get_to(e.triggers);
                if (args.contains("actions"))
                    args.at("actions").get_to(e.actions);
                doc.replaceEventData(i, e);
            }
            result = {{"index", i},       {"flags", e.flags},       {"interval", e.interval},
                      {"delay", e.delay}, {"triggers", e.triggers}, {"actions", e.actions}};
        } else if (name == "object_update" || name == "object_property" ||
                   name == "object_delete" || name == "object_duplicate" || name == "object_copy" ||
                   name == "object_paste") {
            check(!workspace.empty());
            size_t i = name == "object_paste" ? 0 : index(args);
            if (name == "object_update") {
                const auto &o = objects.at(i);
                check(args.size() > 1);
                doc.edit(i, args.value("x", o.x), args.value("y", o.y), args.value("z", o.z),
                         args.value("heading", double(o.heading)));
            } else if (name == "object_property") {
                doc.editProperty(i, fields.at(args.at("property").get<string>()),
                                 args.at("value").get<double>());
            } else if (name == "object_delete") {
                doc.erase(i);
                selected = -1;
                result = {{"removed", i}};
            } else if (name == "object_copy")
                doc.copy(i);
            else {
                double x = args.value("dx", 2.), y = args.value("dy", 0.), z = args.value("dz", 0.);
                i = name == "object_paste" ? doc.paste(x, y, z)
                                           : doc.duplicate(editor::Selection{i}, x, y, z).at(0);
            }
            if (name != "object_delete") {
                selected = int(i);
                result = object(i, true);
            }
        } else if (name == "history_undo" || name == "history_redo") {
            bool undo = name == "history_undo";
            check(!workspace.empty() && (undo ? doc.canUndo() : doc.canRedo()));
            if (undo)
                doc.undo();
            else
                doc.redo();
            selected = -1;
            result = {{"dirty", app.dirty()},
                      {"scriptRevision", revision},
                      {"canUndo", doc.canUndo()},
                      {"canRedo", doc.canRedo()}};
        } else if (name == "mission_save") {
            string folder = args.at("name");
            save(code, folder);
            result = {{"folder", folder}, {"file", code + ".bms"}};
        } else if (name == "mission_validate") {
            const auto report = doc.review();
            result = {{"decoded", true}, {"playerStarts", report.starts},
                      {"repeatedSerials", report.repeated}, {"missingRoutes",report.missingRoutes},
                      {"overlappingStarts",report.overlapping},{"warnings",report.warnings},
                      {"simulationTested", false}};
        } else if (name == "viewport_camera" || name == "viewport_focus") {
            if (args.contains("index") || name == "viewport_focus") {
                auto i = index(args);
                auto &o = objects.at(i);
                selected = int(i);
                view.focus(o.x, o.y, o.z);
            }
            view.focus(args.value("x", view.x), args.value("y", view.y), args.value("z", view.z));
            view.top = args.value("top", view.top);
            view.yaw = args.value("yaw", view.yaw);
            view.pitch = args.value("pitch", view.pitch);
            view.distance = args.value("distance", view.distance);
            result = {{"index", selected},   {"x", view.x},
                      {"y", view.y},         {"z", view.z},
                      {"top", view.top},     {"yaw", view.yaw},
                      {"pitch", view.pitch}, {"distance", view.distance}};
        }
#if SDL_VERSION_ATLEAST(3, 4, 0)
        else if (name == "viewport_capture") {
            Canvas c{960, 540, std::vector<uint32_t>(960 * 540)};
            // A shallow scene clone keeps editor picking and viewport dimensions intact.
            View preview = view;
            preview.split = false;
            if(!app.liveMcp && !doc.environment().empty())
                WeatherPanel::preview(preview,game,doc.environment(),doc.fogDistance());
            preview.draw(c, 0, 0, c.w, c.h, doc, selected);
            return pngFrame(std::move(c));
        }
#endif
        return {{"type", "text"},
                {"text", result.dump(-1, ' ', false, Json::error_handler_t::replace)}};
    }
};

bool valid(const Json &schema, const Json &args) {
    auto type = schema.at("type");
    if (type == "object") {
        if (!args.is_object())
            return false;
        for (auto &key : schema.at("required"))
            if (!args.contains(key.get<string>()))
                return false;
        auto &props = schema.at("properties");
        for (auto &[key, v] : args.items())
            if (!props.contains(key) || !valid(props.at(key), v))
                return false;
        return true;
    }
    if (type == "array") {
        if (!args.is_array() || args.size() > schema.at("maxItems").get<size_t>() ||
            args.size() < schema.value("minItems", 0u))
            return false;
        for (auto &v : args)
            if (!valid(schema.at("items"), v))
                return false;
        return true;
    }
    if (type == "string") {
        if (!args.is_string())
            return false;
        if (schema.contains("maxLength")){
            const auto &s=args.get_ref<const string&>();
            size_t characters=0;
            for(unsigned char c:s)characters+=(c&192)!=128;
            if(characters>schema["maxLength"].get<size_t>())return false;
        }
        if (!schema.contains("enum"))
            return true;
        for (auto &v : schema.at("enum"))
            if (v == args)
                return true;
        return false;
    }
    if (type == "boolean")
        return args.is_boolean();
    return args.is_number() && (type == "number" || args.is_number_integer()) &&
           args.get<double>() >= schema.at("minimum").get<double>() &&
           args.get<double>() <= schema.at("maximum").get<double>();
}
#include "mcp_protocol.inl"
} // namespace

int runMcp(const std::filesystem::path &game, const std::string &code,
           const std::filesystem::path &workspace, bool live) {
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    try {
        Editor editor;
        editor.liveMcp = live;
        if (live)
            editor.loadSettings(false);
        Session s(editor);
        s.game = fs::canonical(game);
        if (!workspace.empty())
            s.workspace = destination(s.game, workspace);
        editor.loadCampaign(game, code);
        editor.ensureScript();
        s.script = editor.script.content();
        Protocol protocol(s);
        if (live) {

            LivePipe channel(
                [&](const string &line, const Canvas &frame, bool busy) {
                    return protocol.exchange(line.c_str(), &frame, busy);
                },
                [&] {
                    editor.liveMcp = false;
                    editor.notice = "MCP disconnected";
                    if (!editor.dirty() && !editor.modelDirty() && !editor.audio && !editor.texture)
                        requestQuit();
                });
            return run(editor, "OpenBHD Mission Editor", &channel);
        }
        char line[65538];
        while (std::cin.getline(line, sizeof line)) {
            auto response = protocol.exchange(line);
            if (!response.empty())
                std::cout << response << std::endl;
            if (!std::cout)
                return 1;
        }
        return std::cin.eof() ? 0 : 2;
    } catch (const std::exception &) {
        std::cerr << "Could not open campaign preview.\n";
        return 1;
    }
}
#endif
