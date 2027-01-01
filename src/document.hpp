#pragma once
class SaveBatch;
#include <cstddef>
#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace editor {
using Selection = std::vector<std::size_t>;
enum class Property {
    Team,
    Stance,
    Group,
    Route,
    Waypoint,
    Radius,
    Alert,
    Fov,
    AttackDistance,
    Advancement,
    Attributes,
    RemoveIfMore,
    RemoveIfLess
};
struct Marker {
    enum Kind { Spawn, Waypoint, Destination } kind = Spawn;
    int slot = 1, route = 1, radius = 4, number = 1;
    bool loop = false;
    std::optional<int> heading;
    std::string effect;
};
struct Object {
    int type, id, partition, heading, team, group, route, waypoint;
    double x, y, z;
    std::string model;
    int pitch=0;
};

using Record = std::array<int32_t, 8>;
struct EventData {
    uint32_t flags = 0, interval = 0, delay = 0;
    std::vector<Record> triggers, actions;
};

struct Settings {
    std::string title, environment;
    int fog, saves, starts;
    float zoom;
    bool reverse;
};
struct Review {
    int starts = 0, repeated = 0, missingRoutes = 0, overlapping = 0;
    std::vector<std::string> warnings;
};

class Document {
    friend class Compounds;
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
    void save(const std::filesystem::path &, SaveBatch *batch = nullptr);
    const Bytes &bytes() const { return state.bytes; }
    const std::vector<Object> &objects() const { return state.objects; }
    std::string title() const;
    Settings settings() const;
    void applySettings(const Settings &);
    Review review() const;
    static const std::vector<std::string> &environments();
    std::string environment() const;
    int fogDistance() const;
    void setEnvironment(const std::string &name, int fog);
    Document blank(const std::string &title) const;
    Selection starts() const;
    Selection setStarts(int count, double spacing = 1.5);
    bool coop() const;
    std::size_t placeMarker(const Document &library, const Marker &, double x, double y, double z);
    bool routeClosed(int route) const {
        return !bytes().empty() && route > 0 && route <= 124 &&
               !(bytes()[state.first + 176 * objects().size() + route * 136] & 1);
    }
    bool routeLoops(int route) const;
    void routeSettings(size_t index, int radius, bool loop);
    void arrivalSpeed(size_t index, bool group, int target, int speed, int holdSeconds=0);
    std::string destinationEffect(std::size_t index) const;
    int areas() const;
    Record area(int index) const;
    void replaceArea(int index, const Record &row);
    std::size_t insertFrom(const Document &source, std::size_t index, double x, double y, double z);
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
    Selection duplicate(const Selection &, double dx = 2, double dy = 0, double dz = 0);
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
