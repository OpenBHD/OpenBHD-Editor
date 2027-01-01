#include "mcp.hpp"
#include <iostream>
#ifndef OPENBHD_MCP
int runMcp(const std::filesystem::path &, const std::string &, const std::filesystem::path &) {
    std::cerr << "Rebuild the editor with MCP enabled.\n";
    return 2;
}
#else
#include "atomic.hpp"
#include "campaign.hpp"
#include "document.hpp"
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

Json capture(View &view, const editor::Document &doc, int selected) {
    Canvas c{960, 540, std::vector<uint32_t>(960 * 540)};
    view.draw(c, 0, 0, c.w, c.h, doc, selected);
    for (auto &pixel : c.pixels)
        pixel |= 0xff000000;
    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface(
        SDL_CreateSurfaceFrom(c.w, c.h, SDL_PIXELFORMAT_ARGB8888, c.pixels.data(), 4 * c.w),
        SDL_DestroySurface);
    std::vector<unsigned char> png(4 * 1024 * 1024);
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
Json tools(bool edit) {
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
    add("mission_inspect", "Read the loaded mission title and counts.", Json::object());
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
    add("mission_validate", "Check starts and duplicate serials. No simulation.", Json::object());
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
    add("viewport_capture", "Render the session camera as a 960 by 540 PNG.", Json::object());
#endif
    if (edit) {
        writing = true;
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

struct Session {
    editor::Document doc;
    View view;
    fs::path game, workspace;
    string script, savedScript;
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
    int selected = -1;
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
                     {"model", o.model},
                     {"partition", o.partition},
                     {"x", o.x},
                     {"y", o.y},
                     {"z", o.z},
                     {"heading", o.heading},
                     {"group", o.group},
                     {"route", o.route},
                     {"waypoint", o.waypoint},
                     {o.type == 6001 ? "stance" : "team", o.team}};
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
        bool baseWritten = false, scriptWritten = false;
        try {
            writeAtomic(meta, code);
            baseWritten = true;
            if (!script.empty()) {
                writeAtomic(wac, script);
                scriptWritten = true;
            }
            view.saveLand(file);
            doc.save(file);
            savedScript = script;
        } catch (...) {
            std::error_code ec;
            fs::remove(fs::path(file).replace_extension(".land"), ec);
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
        if (name == "mission_inspect" || name == "editor_status")
            result = {{"code", code},
                      {"title", doc.title()},
                      {"objects", objects.size()},
                      {"events", doc.events()},
                      {"editable", !workspace.empty()},
                      {"dirty", doc.dirty() || view.landDirty() || script != savedScript},
                      {"scriptRevision", revision},
                      {"selected", selected},
                      {"canUndo", doc.canUndo()},
                      {"canRedo", doc.canRedo()},
                      {"canPaste", doc.canPaste()}};
        else if (name == "script_read")
            result = readScript(args.value("start", 1), args.value("count", 100));
        else if (name == "script_replace") {
            check(!workspace.empty() && revision == args.at("revision") && revision < 1000000);
            const auto value = args.at("text").get<string>();
            check(value.find('\0') == string::npos);
            script = wac::latin(value.c_str(), script.find("\r\n") == string::npos ? "\n" : "\r\n");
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
            result = {{"dirty", doc.dirty() || view.landDirty() || script != savedScript},
                      {"scriptRevision", revision},
                      {"canUndo", doc.canUndo()},
                      {"canRedo", doc.canRedo()}};
        } else if (name == "mission_save") {
            string folder = args.at("name");
            save(code, folder);
            result = {{"folder", folder}, {"file", code + ".bms"}};
        } else if (name == "mission_validate") {
            int starts = 0, repeats = 0;
            std::set<int> ids;
            for (auto &o : objects) {
                starts += o.type == 6001;
                repeats += !ids.insert(o.id).second;
            }
            result = {{"decoded", true},
                      {"playerStarts", starts},
                      {"repeatedSerials", repeats},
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
        else if (name == "viewport_capture")
            return capture(view, doc, selected);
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
} // namespace
int runMcp(const std::filesystem::path &game, const string &code,
           const std::filesystem::path &workspace) {
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    try {
        Session s;
        s.game = fs::canonical(game);
        if (!workspace.empty())
            s.workspace = destination(s.game, workspace);
        if (!importCampaign(game, code, s.doc, s.view))
            return 1;
        s.savedScript = s.script = campaignScript(game, code);
        for (auto &o : s.doc.objects())
            if (o.type == 6001) {
                s.view.focus(o.x, o.y, o.z);
                break;
            }
        auto list = tools(!s.workspace.empty());
        bool started = false;
        char line[65538];
        while (std::cin.getline(line, sizeof line)) {
            Json reply = {{"jsonrpc", "2.0"}, {"id", nullptr}};
            auto fail = [&](int n, string msg) {
                reply["error"] = {{"code", n}, {"message", msg}};
            };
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
                    continue;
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
                            {"serverInfo", {{"name", "openbhd-editor"}, {"version", "0.1.0"}}}};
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
                        else
                            reply["result"] = {
                                {"content", Json::array({s.call(name, args, code)})}};
                    } else
                        fail(-32601, "Method not found");
                }
            } catch (const std::exception &) {
                fail(-32602, "Invalid parameters or unavailable preview");
            }
            std::cout << reply.dump() << std::endl;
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
