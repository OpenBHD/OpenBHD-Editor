// The editor reads this stream locally. Never put decoded game assets in a project.
#include "actors.hpp"
#include "motion.hpp"
#include "terrain.hpp"
#include <iostream>
#include <cmath>
#include <map>
#include <set>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
using namespace bhd;
namespace fs = std::filesystem;

using Mesh = std::vector<Triangle>;
using Image = std::shared_ptr<const Bytes>;

static void exportScene(std::ostream &out, const fs::path &root, const std::string &code,
                        const std::set<int> &extras, GroundTiles *tiles = nullptr, Terrain *detail = nullptr,
                        const int *waterLevel = nullptr) {
    auto write = [&](auto value) {
        static_assert(sizeof(value) == 4);
        out.write(reinterpret_cast<const char *>(&value), 4);
    };
    auto block = [&](const auto &values) {
        if (!values.empty())
            out.write(reinterpret_cast<const char *>(values.data()),
                      values.size() * sizeof(values[0]));
    };
    Mission m = load(root, code);
    if (waterLevel) m.waterLevel = *waterLevel;
#ifndef OPENBHD_ENGINE
    m.waterLevel = 0; // Stream consumers may apply the document waterline after loading.
#endif
    Terrain t = loadTerrain(root, m);
    if (tiles) *tiles = std::move(t.tiles);
    if(detail){
        detail->detail = std::move(t.detail);
        detail->detailSize=t.detailSize;
        detail->detailMean=t.detailMean;
        detail->detailRepeat=t.detailRepeat;
    }
    for (auto type : extras) {
        Object item;
        item.type = type;
        m.objects.push_back(item);
    }
    World world = loadWorld(root, m);
    std::map<int, std::shared_ptr<const Mesh>> meshes;
    for (const auto &o : world.objects)
        meshes.emplace(o.type, o.mesh);
    std::map<std::string, std::shared_ptr<const Mesh>> actors;
    for (const auto &o : m.objects) {
        std::string model = actorModel(o.type);
        if (model.empty() || meshes.count(o.type))
            continue;
        auto &shared = actors[model];
        if (!shared) {
            auto rig = loadRig(root, model + ".3di");
            auto clip = loadMotion(root, model == "croc" ? "crc_idle.bad" : "dt1idlea.bad");
            shared = std::make_shared<Mesh>(rig.pose(clip.sample(rig, 0)));
        }
        meshes.emplace(o.type, shared);
    }
    using Material = std::pair<Image, bool>;
    std::map<Material, int> palette;
    std::vector<Material> images;
    for (auto &[type, mesh] : meshes)
        for (auto &face : *mesh)
            if (face.texture &&
                palette.emplace(Material{face.texture, face.cutout}, int(images.size())).second)
                images.emplace_back(face.texture, face.cutout);
    if (images.size() > 1024)
        throw std::runtime_error("Too many materials for the editor texture atlas");
    write(0x31444842);
    write(t.side);
    write(t.originX);
    write(t.originY);
    write(int(t.wrapX));
    write(int(t.wrapY));
    write(float(t.water));
    write(int(images.size()));
    write(int(meshes.size()));
    block(t.sectors);
    block(t.depths);
    block(t.colors);
    std::vector<uint32_t> tile(128 * 128);
    for (const auto &[image, cutout] : images) {
        for (int y = 0; y < 128; ++y)
            for (int x = 0; x < 128; ++x) {
                auto c = texel(*image, (x + .5) / 128., (y + .5) / 128., cutout);
                tile[x + y * 128] = (c & 0x1000000) ? 0
                                                    : 0xff000000 | ((c & 255) << 16) |
                                                          (c & 0xff00) | ((c >> 16) & 255);
            }
        block(tile);
    }
    // TS06 includes invalid UVs on model 6233. Limit the conversion to the retail exporter.
    auto coordinate = [](float v) { return std::isfinite(v) && std::abs(v) < 1e6f ? v : 0.f; };
    for (auto &[type, mesh] : meshes) {
        write(type);
        write(int(mesh->size() * 3));
        std::vector<float> vertices;
        vertices.reserve(mesh->size() * 24);
        for (const auto &face : *mesh) {
            auto n = unitNormal(cross(face.b - face.a, face.c - face.a));
            int id = face.texture ? palette.at({face.texture, face.cutout}) : -1;
            int i = 0;
            for (auto v : {face.a, face.b, face.c}) {
                const auto uv = face.uv[i++];
                vertices.insert(vertices.end(),
                                {float(v.x), float(v.z), float(v.y), coordinate(uv.x), coordinate(uv.y),
                                 float(id), float(face.color & 0xffffff),
                                 float(.72 + .28 * std::abs(n.y * .85 + n.x * .4 + n.z * .3))});
            }
        }
        block(vertices);
    }
}
#ifndef OPENBHD_ENGINE
#ifdef _WIN32
int wmain(int argc, wchar_t **argv) {
    _setmode(_fileno(stdout), _O_BINARY);
#else
int main(int argc, char **argv) {
#endif
    try {
        if (argc < 3)
            throw std::runtime_error("Usage: preview GAME CODE [TYPE ...]");
        std::set<int> extra;
        for (int i = 3; i < argc; ++i)
            extra.insert(std::stoi(fs::path(argv[i]).string()));
        exportScene(std::cout, argv[1], fs::path(argv[2]).string(), extra);
        return std::cout ? 0 : 1;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}

#endif
