#pragma once
#include <cstddef>
#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace editor {
using Selection = std::vector<std::size_t>;
enum class Property {
    Team, Stance, Group, Route, Waypoint, Radius, Alert, Fov, AttackDistance,
    Advancement, Attributes, RemoveIfMore, RemoveIfLess
};
struct Object {
    int type, id, partition, heading, team, group, route, waypoint;
    double x, y, z;
    std::string model;
};

using Record = std::array<int32_t, 8>;
struct EventData {
    uint32_t flags = 0, interval = 0, delay = 0;
    std::vector<Record> triggers, actions;
};

class Document {
    using Bytes = std::vector<unsigned char>;
    struct Snapshot {
        Bytes bytes;
        std::vector<Object> objects;
        std::size_t first = 0;
    };
    Snapshot state;
    Bytes saved;
    struct Item {
        int partition;
        Bytes row;
    };
    using Group = std::vector<Item>;
    Group clipboard;
    std::vector<Bytes> past, future;
    static Snapshot decode(Bytes);
    static void push(std::vector<Bytes> &, Bytes &);
    void commit(Bytes, bool markers = false);
    Selection insert(const Group &, double, double, double);
    Group collect(const Selection &) const;
    void validate(const Selection &) const;

  public:
    void load(const std::filesystem::path &);
    void loadBytes(Bytes);
    void save(const std::filesystem::path &);
    const Bytes &bytes() const { return state.bytes; }
    const std::vector<Object> &objects() const { return state.objects; }
    std::string title() const;
    int events() const;
    EventData eventData(int index) const;
    void replaceEventData(int index, const EventData &event);
    bool dirty() const { return state.bytes != saved; }
    bool canUndo() const { return !past.empty(); }
    bool canRedo() const { return !future.empty(); }
    bool canPaste() const { return !clipboard.empty(); }
    void undo();
    void redo();
    // Selection indices refer to the current mission revision. Rebuild after structural edits.
    void copy(const Selection &);
    void erase(const Selection &);
    void transform(const Selection &, double dx, double dy, double dz, double degrees = 0);
    Selection duplicate(const Selection &,double dx=2,double dy=0,double dz=0);
    Selection pasteGroup(double dx = 2, double dy = 0, double dz = 0);
    void copy(std::size_t);
    void erase(std::size_t);
    int64_t property(std::size_t, Property) const;
    void editProperty(std::size_t, Property, double value);
    void edit(std::size_t, double x, double y, double z, double heading);
    std::size_t paste(double dx = 2, double dy = 0, double dz = 0);
    std::size_t duplicate(std::size_t);
};
} // namespace editor
