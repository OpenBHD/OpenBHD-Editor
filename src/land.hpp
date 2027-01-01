#pragma once
#include "atomic.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <unordered_map>
#include <vector>

// Sparse edits are keyed by signed world coordinates, never by repeated terrain sector.
struct Land {
    using Bytes = std::vector<unsigned char>;
    struct Cell {
        int height = -1, color = -1;
        uint32_t layers = 0;
    };
    struct Change {
        uint32_t key;
        Cell before, after;
        bool existed;
    };
    struct Stroke {
        std::vector<Change> changes;
        Bytes beforeTiles, afterTiles;
        bool texture = false;
        int beforeWater = -1, afterWater = -1;
        uint64_t from = 0, to = 0;
    };
    std::unordered_map<uint32_t, Cell> cells;
    Bytes tiles;
    std::unordered_map<uint32_t, size_t> tracked;
    size_t slot(int layer) const {
        size_t offset = 0;
        for (int k = 0; k < layer && !tiles.empty(); k++)
            offset += 4 + (tiles[offset] ? tileSize : 0);
        return offset;
    }
    int repeat(int layer) const { return tiles.empty() ? 0 : tiles[slot(layer)]; }
    uint32_t pigment(int i, int j, uint32_t base, const Cell &cell) const {
        if (cell.color >= 0)
            base = cell.color;
        auto opacity = cell.layers;
        if (!opacity)
            return base;
        auto mix = [](uint32_t a, uint32_t b, unsigned t) {
            auto channel = [&](unsigned shift) {
                return ((((a >> shift) & 255) * (256 - t) + ((b >> shift) & 255) * t) >> 8)
                       << shift;
            };
            return channel(16) | channel(8) | channel(0);
        };
        size_t offset = 0;
        for (int k = 0; k < 3 && opacity; k++, opacity >>= 8) {
            int meters = tiles[offset];
            offset += 4;
            if (!meters)
                continue;
            if (opacity & 255) {
                double u = i * 128. / meters - .5, v = -j * 128. / meters - .5;
                int x = int(std::floor(u)), y = int(std::floor(v));
                auto pixel = [&](int a, int b) {
                    size_t n = offset + 3 * ((a & 127) + 128 * (b & 127));
                    return uint32_t(tiles[n] << 16 | tiles[n + 1] << 8 | tiles[n + 2]);
                };
                auto row = [&](int a) {
                    return mix(pixel(x, a), pixel(x + 1, a), unsigned((u - x) * 256));
                };
                base = mix(base, mix(row(y), row(y + 1), unsigned((v - y) * 256)),
                           (opacity & 255) * 256 / 255);
            }
            offset += tileSize;
        }
        return base;
    }
    int sea = -1;
    std::vector<Stroke> history;
    size_t cursor = 0;
    uint64_t revision = 0, serial = 0, saved = 0;
    std::filesystem::path source;
    static constexpr size_t limit = 262144, tileSize = 128 * 128 * 3;
    static bool inside(int i, int j) {
        return i >= -32768 && i <= 32767 && j >= -32768 && j <= 32767;
    }
    static uint32_t key(int i, int j) { return uint16_t(i) | (uint32_t(uint16_t(j)) << 16); }
    const Cell *at(int i, int j) const {
        if (cells.empty() || !inside(i, j))
            return nullptr;
        auto it = cells.find(key(i, j));
        return it == cells.end() ? nullptr : &it->second;
    }
    void replay(const Stroke &s, bool forward) {
        for (auto &c : s.changes) {
            if ((!forward && !c.existed) ||
                (forward && c.after.color < 0 && c.after.height < 0 && !c.after.layers))
                cells.erase(c.key);
            else
                cells[c.key] = forward ? c.after : c.before;
        }
        if (s.texture)
            tiles = forward ? s.afterTiles : s.beforeTiles;
        sea = forward ? s.afterWater : s.beforeWater;
        revision = forward ? s.to : s.from;
    }
    bool apply(Stroke s, uint64_t *drag = nullptr) {
        if (s.changes.empty() && s.beforeWater == s.afterWater && !s.texture)
            return false;
        auto added =
            std::count_if(s.changes.begin(), s.changes.end(), [](auto &c) { return !c.existed; });
        if (cells.size() + added > limit)
            throw std::runtime_error("Terrain edit limit exceeded");
        s.from = revision;
        s.to = ++serial;
        if (drag && *drag && *drag == revision && cursor == history.size() && cursor &&
            saved != revision) {
            auto &prior = history.back();
            for (const auto &c : s.changes) {
                auto loc = tracked.emplace(c.key, prior.changes.size());
                if (loc.second)
                    prior.changes.push_back(c);
                else
                    prior.changes[loc.first->second].after = c.after;
            }
            prior.to = s.to;
            *drag = s.to;
            replay(s, true);
            return true;
        }
        tracked.clear();
        if (drag) {
            *drag = s.to;
            for (size_t k = 0; k < s.changes.size(); k++)
                tracked[s.changes[k].key] = k;
        }
        history.resize(cursor);
        history.push_back(std::move(s));
        replay(history.back(), true);
        size_t bytes = 0;
        for (auto &item : history)
            bytes += item.changes.capacity() * sizeof(Change) + item.beforeTiles.size() +
                     item.afterTiles.size();
        while (history.size() > 1 && (history.size() > 48 || bytes > 32 * 1024 * 1024)) {
            const auto &first = history.front();
            bytes -= first.changes.capacity() * sizeof(Change) + first.beforeTiles.size() +
                     first.afterTiles.size();
            history.erase(history.begin());
        }
        cursor = history.size();
        return true;
    }
    void read(const std::filesystem::path &file) {
        auto check = [](bool ok) {
            if (!ok)
                throw std::runtime_error("Invalid terrain sidecar");
        };
        auto status = std::filesystem::symlink_status(file);
        if (!std::filesystem::exists(status))
            return;
        check(std::filesystem::is_regular_file(status));
        auto n = std::filesystem::file_size(file);
        check(n >= 12 && n <= 24 + 3 * tileSize + 16 * limit);
        Bytes b(n);
        check(bool(
            std::ifstream(file, std::ios::binary).read(reinterpret_cast<char *>(b.data()), n)));
        std::string magic(b.begin(), b.begin() + 8);
        bool layered = magic == "BHDTERR2";
        check(layered || magic == "BHDTERR1");
        size_t pos = 8;
        auto word = [&]() {
            check(pos + 4 <= n);
            uint32_t v = 0;
            for (int k = 0; k < 4; ++k)
                v |= uint32_t(b[pos++]) << (k * 8);
            return v;
        };
        sea = int32_t(word());
        check(sea >= -1 && sea <= 65535);
        uint32_t mask = 0;
        if (layered) {
            for (int k = 0; k < 3; ++k) {
                auto repeat = word();
                if (!repeat)
                    continue;
                check(repeat <= 128 && pos + tileSize <= n);
                pos += tileSize;
                mask |= 255u << (8 * k);
            }
            tiles.assign(b.begin() + 12, b.begin() + pos);
        }
        size_t stride = layered ? 16 : 12;
        check((n - pos) % stride == 0 && (n - pos) / stride <= limit);
        while (pos < n) {
            auto id = word();
            Cell c{int32_t(word()), int32_t(word()), layered ? word() : 0};
            check(c.height >= -1 && c.height <= 65535 && c.color >= -1 && c.color <= 0xffffff &&
                  !(c.layers & ~mask));
            check(cells.emplace(id, c).second);
        }
        source = file;
    }
    Bytes bytes() const {
        if(source.empty()&&revision==0)return {};
        Bytes b{'B', 'H', 'D', 'T',
                'E', 'R', 'R', static_cast<unsigned char>(tiles.empty() ? '1' : '2')};
        auto word = [&](uint32_t n) {
            for (int k = 0; k < 4; ++k)
                b.push_back(static_cast<unsigned char>(n >> (k * 8)));
        };
        word(sea);
        b.insert(b.end(), tiles.begin(), tiles.end());
        std::vector<uint32_t> keys;
        for (auto &p : cells)
            keys.push_back(p.first);
        std::sort(keys.begin(), keys.end());
        for (auto k : keys) {
            auto &c = cells.at(k);
            word(k);
            word(c.height);
            word(c.color);
            if (!tiles.empty())
                word(c.layers);
        }
        return b;
    }
    void write(const std::filesystem::path &file, SaveBatch *batch = nullptr) {
        if (source != file && std::filesystem::exists(std::filesystem::symlink_status(file)))
            throw std::runtime_error("A terrain file already exists. Choose another mission name.");
        if (source == file && saved == revision)
            return;
        if (source.empty() && revision == 0)
            return;
        const auto b=bytes();
        writeAtomic(file, b, batch);
        onSaved(batch, [this, file = file]() mutable {
            source.swap(file);
            saved = revision;
        });
    }
};
