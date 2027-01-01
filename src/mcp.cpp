#include "mcp.hpp"
#include <iostream>
#ifndef OPENBHD_MCP
int runMcp(const std::filesystem::path &, const std::string &) {
    std::cerr << "Rebuild the editor with MCP enabled.\n";
    return 2;
}
#else
#include "campaign.hpp"
#include "document.hpp"
#include "platform.hpp"
#include "view.hpp"
#include <cmath>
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
Json tools() {
    Json result = Json::array();
    auto add = [&](string name, string description, Json properties) {
        result.push_back(
            {{"name", name},
             {"description", description},
             {"annotations", {{"readOnlyHint", true}, {"openWorldHint", false}}},
             {"inputSchema",
              {{"type", "object"}, {"properties", properties}, {"additionalProperties", false}}}});
    };
    auto number = [](int a, int b, string type = "integer") {
        return Json{{"type", type}, {"minimum", a}, {"maximum", b}};
    };
    add("mission_inspect", "Read the loaded mission title and counts.", Json::object());
    add("mission_objects", "List objects by zero-based index in pages of up to 100.",
        {{"offset", number(0, 1000000)}, {"limit", number(1, 100)}});
    add("mission_validate", "Check starts and duplicate serials. No simulation.", Json::object());
    add("viewport_camera", "Inspect or adjust this session's camera. Select an object by index.",
        {{"index", number(0, 1000000)},
         {"yaw", number(-360, 360, "number")},
         {"pitch", number(4, 85, "number")},
         {"distance", number(3, 500, "number")},
         {"top", {{"type", "boolean"}}}});
#if SDL_VERSION_ATLEAST(3, 4, 0)
    add("viewport_capture", "Render the session camera as a 960 by 540 PNG.", Json::object());
#endif
    return result;
}

struct Session {
    editor::Document doc;
    View view;
    int selected = -1;
    Json call(const string &name, const Json &args, const string &code) {
        Json result;
        auto &objects = doc.objects();
        if (name == "mission_inspect")
            result = {{"code", code},
                      {"title", doc.title()},
                      {"objects", objects.size()},
                      {"events", doc.events()}};
        else if (name == "mission_objects") {
            size_t begin = args.value("offset", 0), limit = args.value("limit", 50);
            result = {{"objects", Json::array()}, {"total", objects.size()}};
            for (size_t i = begin; i < std::min(begin + limit, objects.size()); i++) {
                auto &o = objects[i];
                result["objects"].push_back({{"index", i},
                                             {"ssn", o.id},
                                             {"type", o.type},
                                             {"model", o.model},
                                             {"partition", o.partition},
                                             {"x", o.x},
                                             {"y", o.y},
                                             {"z", o.z},
                                             {"heading", o.heading}});
            }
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
        } else if (name == "viewport_camera") {
            if (args.contains("index")) {
                auto i = args.at("index").get<size_t>();
                auto &o = objects.at(i);
                selected = int(i);
                view.focus(o.x, o.y, o.z);
            }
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
    if (!args.is_object())
        return false;
    for (auto &[key, v] : args.items()) {
        if (!schema.contains(key))
            return false;
        auto &p = schema[key];
        if (p["type"] == "boolean") {
            if (!v.is_boolean())
                return false;
        } else if (!v.is_number() || (p["type"] == "integer" && !v.is_number_integer()) ||
                   v.get<double>() < p["minimum"].get<double>() ||
                   v.get<double>() > p["maximum"].get<double>())
            return false;
    }
    return true;
}
} // namespace
int runMcp(const std::filesystem::path &game, const string &code) {
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    try {
        Session s;
        if (!importCampaign(game, code, s.doc, s.view))
            return 1;
        for (auto &o : s.doc.objects())
            if (o.type == 6001) {
                s.view.focus(o.x, o.y, o.z);
                break;
            }
        auto list = tools();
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
                        if (tool == list.end() ||
                            !valid((*tool)["inputSchema"]["properties"], args))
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
