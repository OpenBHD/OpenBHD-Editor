#include "document.hpp"
#include "atomic.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <cstring>
#include <set>
namespace editor {
namespace {
using Bytes = std::vector<unsigned char>;
constexpr size_t stride = 176, limit = 64 * 1024 * 1024;
constexpr int start = 6001, waypoint = 6005;
void require(bool valid, const char *reason = "Invalid BMS v17 mission") {
    if (!valid)
        throw std::runtime_error(reason);
}
unsigned word(const Bytes &b, size_t p) { return b[p] | (unsigned(b[p + 1]) << 8); }
uint32_t get(const Bytes &b, size_t p) { return word(b, p) | (word(b, p + 2) << 16); }
void put(Bytes &b, size_t p, uint32_t v, unsigned n = 4) {
    for (unsigned i = 0; i < n; i++)
        b[p + i] = static_cast<unsigned char>(v >> (i * 8));
}
std::string label(const Bytes &b, size_t p, size_t n) {
    std::string out;
    for (size_t i = p; i < p + n && b[i]; i++) {
        if (b[i] >= 128)
            out += char(0xc0 | (b[i] >> 6));
        out += char(b[i] < 128 ? b[i] : 0x80 | (b[i] & 63));
    }
    return out;
}
double position(const Bytes &b, size_t p) { return int32_t(get(b, p)) / 65536.; }
void move(Bytes &b, size_t p, double value) {
    double v = std::round(value * 65536.);
    require(v >= INT32_MIN && v <= INT32_MAX, "Position outside BMS coordinate range");
    put(b, p, uint32_t(int32_t(v)));
}

struct Field {
    size_t offset;
    unsigned width;
    int64_t min, max;
};

// BMS v17 uses a shared byte for player stance and all other objects' teams.
Field fieldFor(Property key, int type) {
    switch (key) {
    case Property::Team:
    case Property::Stance:
        require((type == start) == (key == Property::Stance),
                "Player starts store stance instead of team");
        return {67, 1, 0, UINT8_MAX};
    case Property::Group:
        return {72, 1, 0, 127};
    case Property::Route:
        return {73, 1, 0, 127};
    case Property::Waypoint:
        return {74, 1, 0, UINT8_MAX};
    case Property::Radius:
        return {28, 2, 0, UINT16_MAX};
    case Property::Alert:
        return {66, 1, 0, UINT8_MAX};
    case Property::Fov:
        return {56, 2, 0, UINT16_MAX};
    case Property::AttackDistance:
        return {156, 2, 0, UINT16_MAX};
    case Property::Advancement:
        return {152, 2, INT16_MIN, INT16_MAX};
    case Property::Attributes:
        return {12, 4, 0, UINT32_MAX};
    case Property::RemoveIfMore:
        return {68, 1, 0, UINT8_MAX};
    case Property::RemoveIfLess:
        return {69, 1, 0, UINT8_MAX};
    }
    throw std::runtime_error("Unknown object property");
}

// Marker indices are relative to partition two. Equal waypoint numbers
// retain their authored order, including the repeated point in BH02.
void routes(Bytes &b, const std::vector<Object> &rows, size_t offset) {
    std::array<std::vector<std::pair<int, unsigned>>, 128> groups;
    unsigned index = 0;
    for (auto &o : rows)
        if (o.partition == 2) {
            if (o.type == waypoint && o.route) {
                require(o.route < 128, "Invalid route");
                groups[o.route].emplace_back(o.waypoint, index);
            }
            ++index;
        }
    for (auto &g : groups) {
        auto old = get(b, offset + 4);
        require(old <= 32 && g.size() <= 32, "A route may have at most 32 waypoints");
        std::sort(g.begin(), g.end());
        put(b, offset + 4, uint32_t(g.size()));
        for (size_t i = 0; i < old || i < g.size(); i++)
            put(b, offset + 8 + 4 * i, i < g.size() ? g[i].second : 0);
        offset += 136;
    }
}

} // namespace

Document::Snapshot Document::decode(Bytes b) {
    static_assert(sizeof(size_t) >= 8, "The mission editor needs a 64-bit target");
    require(b.size() >= 616 && b.size() <= limit && get(b, 0) == 0x11534d42);
    const size_t first = 616 + word(b, 578) + word(b, 582);
    size_t total = 0;
    for (int i = 0; i < 4; i++)
        total += get(b, 164 + i * 4);
    size_t table = first + stride * total + 20096 + 32 * word(b, 576);
    require(table + 12 <= b.size());
    size_t count = get(b, table), tests = get(b, table + 4), actions = get(b, table + 8);
    size_t tail = table + 12 + 24 * count + 32 * (tests + actions);
    require(count == get(b, 180) && tail + 4 <= b.size() &&
            tail + 4 + size_t(36) * get(b, tail) == b.size());
    size_t t = 0, a = 0;
    for (size_t i = 0, p = table + 12; i < count; i++, p += 24) {
        require(get(b, p + 4) == t && get(b, p + 8) == a);
        t += b[p + 21];
        a += b[p + 22];
    }
    require(t == tests && a == actions);
    std::vector<Object> rows;
    rows.reserve(total);
    size_t p = first;
    for (int part = 0; part < 4; part++) {
        for (unsigned i = 0; i < get(b, 164 + part * 4); i++, p += stride)
            rows.push_back({int(word(b, p)), int(word(b, p + 8)), part, int16_t(word(b, p + 52)),
                            b[p + 67], b[p + 72], b[p + 73], b[p + 74], position(b, p + 16),
                            position(b, p + 20), position(b, p + 24), label(b, p + 109, 8),int16_t(word(b,p+54))});
    }
    return {std::move(b), std::move(rows), first};
}
void Document::load(const std::filesystem::path &path) {
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input)
        throw std::runtime_error("Mission missing or unreadable. Check the filename and permissions.");
    auto n = input.tellg();
    require(n >= 616 && n <= std::streamoff(limit), "Cannot open BMS mission or file size invalid");
    Bytes b(static_cast<size_t>(n));
    input.seekg(0);
    require(bool(input.read(reinterpret_cast<char *>(b.data()), std::streamsize(n))),
            "Cannot read mission");
    loadBytes(std::move(b));
}
void Document::loadBytes(Bytes bytes) {
    auto next = decode(std::move(bytes));
    saved = next.bytes;
    state = std::move(next);
    past.clear();
    future.clear();
    clipboard.clear();
}
void Document::save(const std::filesystem::path &path, SaveBatch *batch) {
    require(!bytes().empty(), "Open a mission first");
    Bytes copy = bytes();
    auto ext = path.extension().string();
    require(ext.size() == 4 && ext[0] == '.' && (ext[1] == 'b' || ext[1] == 'B') &&
                (ext[2] == 'm' || ext[2] == 'M') && (ext[3] == 's' || ext[3] == 'S'),
            "Use a .bms filename");
    writeAtomic(path, copy, batch);
    onSaved(batch, [this, data = std::move(copy)]() mutable { saved.swap(data); });
}
const std::vector<std::string> &Document::environments() {
    static const std::vector<std::string> names{
        "dawn1", "dawn2", "dawn3", "dawn4", "dawn5",
        "day1", "day2", "day3", "day4", "day5", "day6",
        "dusk1", "dusk2", "dusk3", "dusk4",
        "night1", "night2", "night3", "night4", "night5"};
    return names;
}
std::string Document::environment() const {
    require(!bytes().empty(), "Open a mission first.");
    auto name = label(bytes(), 220, 16);
    for (auto &c : name)
        if (c >= 'A' && c <= 'Z')
            c += 'a' - 'A';
    return name;
}
int Document::fogDistance() const {
    require(!bytes().empty(), "Open a mission first.");
    return int(word(bytes(), 158));
}
void Document::setEnvironment(const std::string &name, int fog) {
    auto current = environment();
    require(std::find(environments().begin(), environments().end(), name) != environments().end(),
            "Choose a stock environment.");
    require(fog >= 0 && fog <= 65535, "Fog distance must be between 0 and 65535.");
    auto b = bytes();
    require(b.size() >= 616);
    put(b, 158, uint32_t(fog), 2);
    if (name != current) {
        std::fill_n(b.begin() + 220, 16, 0);
        std::copy(name.begin(), name.end(), b.begin() + 220);
    }
    commit(std::move(b));
}
std::string Document::title() const {
    return bytes().empty() ? std::string() : label(bytes(), 4, 32);
}
Selection Document::starts() const {
    Selection slots;
    for (size_t i = 0; i < objects().size(); ++i)
        if (objects()[i].type == start)
            slots.push_back(i);
    return slots;
}
bool Document::coop() const { return !bytes().empty() && bytes()[139] == 1; }

bool Document::routeLoops(int route) const {
    require(!bytes().empty() && route >= 1 && route <= 124, "Invalid route");
    return routeClosed(route);
}
void Document::routeSettings(size_t index, int radius, bool loop) {
    require(index < objects().size() && objects()[index].type == waypoint, "Select a waypoint");
    auto route = objects()[index].route;
    require(route >= 1 && route <= 124 && radius >= 0 && radius <= 65535, "Invalid radius or route");
    auto b = bytes();
    put(b, state.first + stride * index + 28, radius, 2);
    auto offset = state.first + stride * objects().size() + route * 136;
    b[offset] = (b[offset] & 0xfe) | (loop ? 0u : 1u);
    commit(std::move(b));
}

// MED uses Reached Waypoint followed by Group or Single Velocity. A timed
// wait adds a delayed resume on the same trigger. Both events undo together.
void Document::arrivalSpeed(size_t index, bool group, int target, int speed, int holdSeconds) {
    require(index < objects().size() && objects()[index].type == waypoint, "Select a waypoint");
    const auto &o = objects()[index];
    require(o.route >= 1 && o.route <= 124, "Invalid route");
    require(target > 0 && (group ? target > 1 && target <= 127 : target != 10000),
            "Select an AI target");
    require(speed >= 0 && speed <= 300 && holdSeconds >= 0 && holdSeconds <= 511 &&
            (!holdSeconds || speed), "Invalid speed or wait time");
    int matches = 0, actors = 0;
    for (auto &a : objects()) {
        matches += a.type == waypoint && a.route == o.route && a.waypoint == o.waypoint;
        actors += a.partition != 2 && (group ? a.group : a.id) == target;
    }
    require(matches == 1, "Ambiguous waypoint number");
    require(actors && (group || actors == 1), "Missing or ambiguous target");
    Record trigger{0, group ? 1 : 2, 7, target, o.route, o.waypoint, -1, 0};
    Record order{0, group ? 11 : 23, 0, target, holdSeconds ? 0 : speed, -1, -1, 0};
    for (int i = 0; i < events(); ++i) {
        auto event = eventData(i);
        if (std::find(event.triggers.begin(), event.triggers.end(), trigger) == event.triggers.end())
            continue;
        for (auto &a : event.actions)
            if (a[3] == target && (a[1] == order[1] ||
                (a[1] == (group ? 3 : 21) && (a[2] == 29 || a[2] == 30))))
                throw std::runtime_error("Speed already set. Edit event " + std::to_string(i) + ".");
    }
    Document trial;
    trial.loadBytes(bytes());
    EventData event;
    event.triggers.push_back(trigger);
    event.actions.push_back(order);
    trial.replaceEventData(trial.events(), event);
    if (holdSeconds) {
        event.delay = uint32_t(holdSeconds) * 4194304u;
        event.actions[0][4] = speed;
        trial.replaceEventData(trial.events(), event);
    }
    commit(std::move(trial.state.bytes));
}
std::string Document::destinationEffect(size_t index) const {
    require(index < objects().size() && objects()[index].type == 6088, "Select a destination");
    return label(bytes(), state.first + stride * index + 117, 31);
}
size_t Document::placeMarker(const Document &library, const Marker &marker, double x, double y,
                             double z) {
    require(!bytes().empty(), "Open a mission first");
    require(!marker.heading || (*marker.heading >= -360 && *marker.heading <= 360),
            "Heading must be between -360 and 360");
    // Validate the complete change before publishing a single undo step. A new
    // player slot also changes the coop flag and waypoint indices.
    Document trial;
    trial.state = state;
    size_t index;
    if (marker.kind == Marker::Spawn) {
        auto slots = starts();
        require(marker.slot >= 1 && marker.slot <= 4 && size_t(marker.slot) <= slots.size() + 1,
                "Add player starts in order");
        if (size_t(marker.slot) > slots.size())
            slots = trial.setStarts(marker.slot);
        index = slots[marker.slot - 1];
        trial.edit(index, x, y, z, marker.heading.value_or(trial.objects()[index].heading));
    } else {
        require(marker.kind == Marker::Waypoint || marker.kind == Marker::Destination,
                "Unknown marker");
        int type = marker.kind == Marker::Waypoint ? waypoint : 6088;
        auto &all = library.objects();
        auto it = std::find_if(all.begin(), all.end(),
                               [&](auto &o) { return o.type == type && o.partition == 2; });
        require(it != all.end(), "The installed library does not contain this marker");
        auto group = library.collect({size_t(it - all.begin())});
        auto &row = group.front().row;
        move(row, 16, x);
        move(row, 20, y);
        move(row, 24, z);
        if (marker.heading)
            put(row, 52, uint16_t(*marker.heading), 2);
        if (type == waypoint) {
            require(marker.route >= 1 && marker.route <= 124, "Route must be 1 to 124");
            require(marker.radius >= 1 && marker.radius <= 65535, "Radius must be 1 to 65535");
            row[73] = static_cast<unsigned char>(marker.route);
            put(row, 28, marker.radius, 2);
        } else {
            require(marker.number >= 1 && marker.number <= 255, "Destination must be 1 to 255");
            for (auto &o : objects())
                require(o.type != 6088 || o.waypoint != marker.number,
                        "Destination number already in use");
            require(marker.effect.size() <= 31 && marker.effect.find(char(0)) == std::string::npos,
                    "Effect names fit 31 Latin-1 characters");
            row[74] = static_cast<unsigned char>(marker.number);
            std::fill(row.begin() + 117, row.begin() + 149, 0);
            std::copy(marker.effect.begin(), marker.effect.end(), row.begin() + 117);
        }
        index = trial.insert(group, 0, 0, 0).front();
        if (type == waypoint)
            put(trial.state.bytes,
                trial.state.first + stride * trial.objects().size() + marker.route * 136,
                marker.loop ? 0 : 1);
    }
    commit(std::move(trial.state.bytes));
    return index;
}

Selection Document::setStarts(int count, double spacing) {
    require(count >= 1 && count <= 4, "Choose one to four players");
    require(spacing > 0 && spacing <= 100, "Use spacing above zero and up to 100 m");
    auto slots = starts();
    require(!slots.empty(), "Missing player start");
    const auto &lead = objects()[slots.front()];
    const size_t total = size_t(count);
    const size_t length = bytes().size() - slots.size() * stride + total * stride;
    require(length <= limit, "Mission too large");
    Bytes b;
    b.reserve(length);
    auto cursor = bytes().begin();
    // Remove only excess starts, preserving interleaved markers and opaque data.
    for (size_t i = total; i < slots.size(); ++i) {
        auto row = bytes().begin() + state.first + slots[i] * stride;
        b.insert(b.end(), cursor, row);
        auto n = 164 + objects()[slots[i]].partition * 4;
        put(b, n, get(b, n) - 1);
        cursor = row + stride;
    }
    if (total > slots.size()) {
        std::array<bool, 10000> used{};
        for (const auto &o : objects())
            if (o.id < int(used.size()))
                used[o.id] = true;
        unsigned serial = 9999;
        const double radians = lead.heading * .017453292519943295;
        const double c = std::cos(radians), s = std::sin(radians);
        const double dx[] = {0, -c, c, -s}, dy[] = {0, s, -s, -c};
        auto first = bytes().begin() + state.first + slots.front() * stride;
        auto after = bytes().begin() + state.first + (slots.back() + 1) * stride;
        require(lead.partition == objects()[slots.back()].partition,
                "Player starts span multiple partitions");
        b.insert(b.end(), cursor, after);
        cursor = after;
        auto n = 164 + lead.partition * 4;
        put(b, n, get(b, n) + uint32_t(total - slots.size()));
        for (size_t slot = slots.size(); slot < total; ++slot) {
            while (serial && used[serial])
                --serial;
            require(serial != 0, "No free serial number");
            auto row = b.size();
            b.insert(b.end(), first, first + stride);
            put(b, row + 8, serial--, 2);
            move(b, row + 16, std::nearbyint((lead.x + spacing * dx[slot]) * 65536.) / 65536.);
            move(b, row + 20, std::nearbyint((lead.y + spacing * dy[slot]) * 65536.) / 65536.);
        }
    }
    b.insert(b.end(), cursor, bytes().end());
    b[139] = count > 1;
    commit(std::move(b), true);
    return starts();
}

static void writeTitle(Bytes &b, const std::string &name) {
    // SDL supplies UTF-8. The BMS header has 31 Latin-1 bytes plus a NUL.
    std::fill_n(b.begin() + 4, 32, 0);
    size_t offset = 4;
    for (size_t i = 0; i < name.size(); ++i) {
        unsigned char ch = name[i];
        if (ch >= 128) {
            require((ch == 194 || ch == 195) && i + 1 < name.size() &&
                        (name[i + 1] & 192) == 128,
                    "Use Latin-1 characters in mission titles");
            ch = static_cast<unsigned char>(((ch & 3) << 6) | (name[++i] & 63));
        }
        require(ch != 0 && offset < 35, "Use at most 31 characters without NUL");
        b[offset++] = ch;
    }
}
Settings Document::settings() const {
    require(!bytes().empty(), "Open a mission first.");
    uint32_t bits = get(bytes(), 572);
    float zoom;
    static_assert(sizeof(zoom) == sizeof(bits));
    std::memcpy(&zoom, &bits, sizeof(bits));
    return {title(), environment(), fogDistance(), bytes()[555], int(starts().size()),
            zoom, bool(bytes()[136] & 32)};
}
void Document::applySettings(const Settings &value) {
    auto before = settings();
    Bytes b = bytes();
    if (value.title != before.title) {
        require(value.title.find_first_not_of(" ") != std::string::npos &&
                    value.title.find_first_of("\r\n\t") == std::string::npos,
                "Enter a single line for the mission title");
        writeTitle(b, value.title);
    }
    if (value.environment != before.environment) {
        require(std::find(environments().begin(), environments().end(), value.environment) != environments().end(),
                "Choose a stock environment");
        std::fill_n(b.begin()+220,16,0);
        std::copy(value.environment.begin(),value.environment.end(),b.begin()+220);
    }
    require(value.fog >= 0 && value.fog <= 65535, "Fog must be between 0 and 65535");
    put(b,158,uint32_t(value.fog),2);
    if(value.saves != before.saves){
        require(value.saves>=0 && value.saves<=9, "Save limit must be 0 to 9");
        b[555]=static_cast<unsigned char>(value.saves);
    }
    if(value.zoom != before.zoom){
        require(value.zoom>=0 && value.zoom<=.99999f, "Map zoom must be 0 to 0.99999");
        uint32_t bits;
        std::memcpy(&bits,&value.zoom,sizeof(bits));
        put(b,572,bits);
    }
    b[136]=static_cast<unsigned char>((b[136]&~32) | (value.reverse?32:0));
    if(value.starts != before.starts){
        Document staged;
        staged.loadBytes(std::move(b));
        staged.setStarts(value.starts);
        b=std::move(staged.state.bytes);
    }
    commit(std::move(b));
}
Review Document::review() const {
    auto slots=starts();
    Review result;
    result.starts=int(slots.size());
    std::set<int> ids, routes;
    for (const auto &o:objects()){
        if(!ids.insert(o.id).second)++result.repeated;
        if(o.type==waypoint)routes.insert(o.route);
    }
    for(const auto &o:objects())
        if(o.partition!=2 && o.route>=1 && o.route<=124 && !routes.count(o.route))
            ++result.missingRoutes;
    if(slots.size()<1 || slots.size()>4)result.warnings.push_back("Use one to four player starts.");
    else {
        if((slots.size()>1)!=coop())result.warnings.push_back("Co-op flag and player count differ.");
        for(size_t a=0;a<slots.size();++a)for(size_t b=0;b<a;++b){
            const auto &u=objects()[slots[a]],&v=objects()[slots[b]];
            if(u.x==v.x && u.y==v.y && u.z==v.z)++result.overlapping;
        }
    }
    if(result.overlapping)result.warnings.push_back("Player starts share a position.");
    if(result.repeated)result.warnings.push_back("Repeated serial numbers: "+std::to_string(result.repeated));
    if(result.missingRoutes)result.warnings.push_back("Objects with no matching waypoint: "+std::to_string(result.missingRoutes));
    if(title().empty())result.warnings.push_back("The title is empty.");
    return result;
}

Document Document::blank(const std::string &name) const {
    const auto slots = starts();
    require(!slots.empty(), "Missing player start");
    const auto &lead = objects()[slots.front()];
    Bytes b(bytes().begin(), bytes().begin() + state.first);
    if (name != title())
        writeTitle(b, name);
    b[139] = 0;
    for (int part = 0; part < 4; ++part)
        put(b, 164 + part * 4, part == lead.partition);
    put(b, 180, 1);
    put(b, 576, 0, 2);
    auto row = bytes().begin() + state.first + slots.front() * stride;
    b.insert(b.end(), row, row + stride);
    auto metadata = bytes().begin() + state.first + objects().size() * stride;
    b.resize(b.size() + 128 * 136, 0);
    b.insert(b.end(), metadata + 128 * 136, metadata + 20096);
    const auto table = b.size();
    b.resize(table + 12 + 24 + 4, 0); // One empty event and an empty trailer.
    put(b, table, 1);
    Document result;
    result.state = decode(std::move(b));
    return result;
}

int Document::areas() const { return bytes().empty() ? 0 : int(word(bytes(), 576)); }
Record Document::area(int index) const {
    require(index >= 0 && index < areas(), "Invalid area index");
    size_t p = state.first + stride * objects().size() + 20096 + 32 * size_t(index);
    Record row{};
    for (size_t i = 0; i < row.size(); ++i)
        row[i] = int32_t(get(bytes(), p + 4 * i));
    return row;
}
void Document::replaceArea(int index, const Record &row) {
    require(!bytes().empty() && index >= 0 && index <= areas(), "Invalid area index");
    const bool append = index == areas();
    if (!append && area(index) == row)
        return;
    require(row[0] > 0 && row[7] >= 0 && row[7] <= 2, "Invalid area number or type");
    if (append || area(index)[0] != row[0])
        for (int i = 0; i < areas(); ++i)
            require(area(i)[0] != row[0], "Area number already in use");
    require(row[1] < row[2] && row[3] < row[4] && (row[7] != 2 || row[5] < row[6]),
            "Minimum must be below maximum on each active axis");
    size_t p = state.first + stride * objects().size() + 20096 + 32 * size_t(index);
    Bytes b = bytes();
    if (append) {
        require(areas() < 255 && b.size() <= limit - 32, "Area table full");
        b.insert(b.begin() + p, 32, 0);
        put(b, 576, areas() + 1, 2);
    }
    for (size_t i = 0; i < row.size(); ++i)
        put(b, p + 4 * i, uint32_t(row[i]));
    commit(std::move(b));
}

int Document::events() const { return bytes().empty() ? 0 : int(get(bytes(), 180)); }
void Document::push(std::vector<Bytes> &stack, Bytes &data) {
    stack.push_back(std::move(data));
    size_t used = 0;
    for (auto &b : stack)
        used += b.size();
    while (used > limit || stack.size() > 100) {
        used -= stack.front().size();
        stack.erase(stack.begin());
    }
}
void Document::commit(Bytes b, bool markers) {
    if (b == bytes())
        return;
    auto next = decode(std::move(b));
    if (markers)
        routes(next.bytes, next.objects, next.first + stride * next.objects.size());
    push(past, state.bytes);
    future.clear();
    state = std::move(next);
}
void Document::undo() {
    if (!canUndo())
        return;
    auto next = decode(past.back());
    push(future, state.bytes);
    past.pop_back();
    state = std::move(next);
}
void Document::redo() {
    if (!canRedo())
        return;
    auto next = decode(future.back());
    push(past, state.bytes);
    future.pop_back();
    state = std::move(next);
}
int64_t Document::property(size_t i, Property key) const {
    require(i < objects().size(), "Select an object");
    auto f = fieldFor(key, objects()[i].type);
    auto p = state.first + i * stride + f.offset;
    if (f.width == 1)
        return bytes()[p];
    if (f.width == 4)
        return get(bytes(), p);
    const int v = int(word(bytes(), p));
    return f.min < 0 && v > INT16_MAX ? v - 65536 : v;
}
void Document::editProperty(size_t i, Property key, double value) {
    require(i < objects().size(), "Select an object");
    const auto type = objects()[i].type;
    auto f = fieldFor(key, type);
    if (!(value >= f.min && value <= f.max && std::trunc(value) == value))
        throw std::runtime_error("Enter a whole number from " + std::to_string(f.min) + " to " +
                                 std::to_string(f.max));
    if (property(i, key) == value)
        return;
    Bytes b = bytes();
    put(b, state.first + i * stride + f.offset, uint32_t(int64_t(value)), f.width);
    commit(std::move(b), type == waypoint && (key == Property::Route || key == Property::Waypoint));
}
void Document::edit(size_t i, double x, double y, double z, double heading) {
    require(i < objects().size(), "Select an object");
    auto p = state.first + i * stride;
    Bytes b = bytes();
    move(b, p + 16, x);
    move(b, p + 20, y);
    move(b, p + 24, z);
    heading = std::round(heading);
    require(heading >= INT16_MIN && heading <= INT16_MAX, "Invalid heading");
    put(b, p + 52, uint16_t(int16_t(heading)), 2);
    commit(std::move(b));
}
void Document::validate(const Selection &indices) const {
    require(!indices.empty() && indices.size() <= 256, "Select 1 to 256 objects");
    auto ordered = indices;
    std::sort(ordered.begin(), ordered.end());
    require(ordered.back() < objects().size(), "Object no longer exists");
    require(std::adjacent_find(ordered.begin(), ordered.end()) == ordered.end(),
            "Duplicate object selection");
}
void Document::transform(const Selection &indices, double dx, double dy, double dz,
                         double degrees) {
    validate(indices);
    require(std::isfinite(degrees), "Invalid rotation");
    double cx = 0, cy = 0;
    for (auto i : indices) {
        cx += objects()[i].x;
        cy += objects()[i].y;
    }
    cx /= indices.size();
    cy /= indices.size();
    // BMS heading increases clockwise. Keep explicit translation free of rotational drift.
    const double turn = std::fmod(std::round(degrees), 360.);
    const double angle = turn * (3.14159265358979323846 / 180.);
    const double c = std::cos(angle), s = std::sin(angle);
    Bytes b = bytes();
    for (auto i : indices) {
        auto &o = objects()[i];
        size_t p = state.first + i * stride;
        double x = o.x, y = o.y;
        if (turn) {
            x = cx + (o.x - cx) * c + (o.y - cy) * s;
            y = cy - (o.x - cx) * s + (o.y - cy) * c;
            int heading = (o.heading + int(turn)) % 360;
            put(b, p + 52, unsigned(heading < 0 ? heading + 360 : heading), 2);
        }
        move(b, p + 16, x + dx);
        move(b, p + 20, y + dy);
        move(b, p + 24, o.z + dz);
    }
    commit(std::move(b));
}
Document::Group Document::collect(const Selection &indices) const {
    validate(indices);
    Group group;
    group.reserve(indices.size());
    for (size_t i : indices) {
        auto part = objects()[i].partition;
        require(indices.size() == 1 || part != 2, "Copy markers one at a time");
        auto it = bytes().begin() + state.first + i * stride;
        group.push_back({part, Bytes(it, it + stride)});
    }
    return group;
}
void Document::copy(size_t i) { copy(Selection{i}); }
void Document::copy(const Selection &indices) { clipboard = collect(indices); }
size_t Document::paste(double x, double y, double z) { return pasteGroup(x, y, z).front(); }
Selection Document::pasteGroup(double x, double y, double z) {
    require(canPaste(), "Copy an object first");
    return insert(clipboard, x, y, z);
}
size_t Document::duplicate(size_t i) { return duplicate(Selection{i}).front(); }
Selection Document::duplicate(const Selection &indices, double dx, double dy, double dz) {
    return insert(collect(indices), dx, dy, dz);
}
size_t Document::insertFrom(const Document &source, size_t index, double x, double y, double z) {
    auto group = source.collect({index});
    const auto &o = source.objects()[index];
    return insert(group, x - o.x, y - o.y, z - o.z).front();
}
Selection Document::insert(const Group &group, double dx, double dy, double dz) {
    require(!bytes().empty() && !group.empty() && group.size() <= 256, "Invalid object group");
    for (const auto &item : group)
        require(item.partition >= 0 && item.partition < 4 && item.row.size() == stride &&
                    (item.partition != 2 || group.size() == 1),
                "Invalid object template");
    require(bytes().size() + stride * group.size() <= limit, "Mission too large");
    std::array<bool, 10000> used{};
    int starts = 0, next = 0;
    for (auto &o : objects()) {
        if (o.id < int(used.size()))
            used[o.id] = true;
        if (o.type == start)
            ++starts;
        if (o.type == waypoint && o.route == group.front().row[73])
            next = std::max(next, o.waypoint + 1);
    }
    unsigned id = 9999;
    Selection result(group.size());
    // Build a single replacement buffer. Keep the original record order and append
    // new rows at each partition boundary. All route data follows the object block.
    Bytes b;
    b.reserve(bytes().size() + group.size() * stride);
    auto source = bytes().begin();
    auto end = source + state.first;
    b.insert(b.end(), source, end);
    bool markers = false;
    for (int part = 0; part < 4; part++) {
        auto n = 164 + 4 * part;
        auto count = get(bytes(), n);
        source = end;
        end = source + count * stride;
        b.insert(b.end(), source, end);
        for (size_t i = 0; i < group.size(); i++) {
            if (group[i].partition != part)
                continue;
            auto row = group[i].row;
            if (word(row, 0) == start)
                require(starts++ < (bytes()[139] == 1 ? 4 : 1), "Player start limit reached");
            if (word(row, 0) == waypoint) {
                require(next <= 255, "Waypoint number unavailable");
                row[74] = static_cast<unsigned char>(next++);
            }
            while (id && used[id])
                --id;
            require(id != 0, "No free serial number");
            put(row, 8, id--, 2);
            move(row, 16, position(row, 16) + dx);
            move(row, 20, position(row, 20) + dy);
            move(row, 24, position(row, 24) + dz);
            result[i] = (b.size() - state.first) / stride;
            b.insert(b.end(), row.begin(), row.end());
            markers |= part == 2;
            ++count;
        }
        put(b, n, count);
    }
    b.insert(b.end(), end, bytes().end());
    commit(std::move(b), markers);
    return result;
}
void Document::erase(size_t i) { erase(Selection{i}); }
void Document::erase(const Selection &indices) {
    validate(indices);
    auto ordered = indices;
    std::sort(ordered.begin(), ordered.end());
    size_t starts =
        std::count_if(objects().begin(), objects().end(), [](auto &o) { return o.type == start; });
    Bytes b;
    b.reserve(bytes().size() - indices.size() * stride);
    auto it = bytes().begin() + state.first;
    b.insert(b.end(), bytes().begin(), it);
    bool markers = false;
    for (auto i : ordered) {
        auto &o = objects()[i];
        if (o.type == start)
            require(--starts > 0, "Cannot delete last player start");
        markers |= o.partition == 2;
        auto p = bytes().begin() + state.first + i * stride;
        b.insert(b.end(), it, p);
        it = p + stride;
        auto n = 164 + o.partition * 4;
        put(b, n, get(b, n) - 1);
    }
    b.insert(b.end(), it, bytes().end());
    commit(std::move(b), markers);
}
} // namespace editor

namespace editor {
namespace {
size_t eventBase(const Bytes &b, size_t first, size_t objects) {
    return first + stride * objects + 20096 + 32 * word(b, 576);
}
} // namespace
EventData Document::eventData(int index) const {
    require(index >= 0 && index < events(), "Invalid event index");
    const auto &b = bytes();
    auto table = eventBase(b, state.first, objects().size());
    auto p = table + 12 + 24 * size_t(index);
    auto base = table + 12 + 24 * size_t(events());
    EventData result;
    result.flags = get(b, p);
    result.interval = get(b, p + 12);
    result.delay = get(b, p + 16);
    auto read = [&](std::vector<Record> &rows, size_t first, size_t n) {
        rows.resize(n);
        size_t offset = base + 32 * first;
        for (auto &row : rows)
            for (auto &v : row) {
                v = int32_t(get(b, offset));
                offset += 4;
            }
    };
    read(result.triggers, get(b, p + 4), b[p + 21]);
    read(result.actions, get(b, table + 4) + get(b, p + 8), b[p + 22]);
    return result;
}

// Rewrite only the selected rule and its two slices. Preserve unknown header
// bytes, opaque opcodes and trailer data. Event IDs always keep their order.
void Document::replaceEventData(int index, const EventData &event) {
    require(index >= 0 && index <= events() && !bytes().empty(), "Invalid event index");
    // Some stock rules use a zero repeat interval or startup triggers.
    // Preserve their exact schedule when only the action payload changes.
    bool unchanged = false;
    if (index < events()) {
        const auto original = eventData(index);
        unchanged = original.flags == event.flags && original.interval == event.interval &&
                    original.delay == event.delay && original.triggers == event.triggers;
        if (unchanged && original.actions == event.actions)
            return;
    }
    require(unchanged || event.flags != 1 || event.interval, "Repeating events need an interval");
    require(unchanged || event.flags != 2 || (!event.interval && event.triggers.empty()),
            "Startup requires zero interval and no triggers");
    require(event.triggers.size() <= 255 && event.actions.size() <= 255,
            "Limit each list to 255 records");
    auto table = eventBase(bytes(), state.first, objects().size());
    auto p = table + 12 + 24 * size_t(index);
    int count = events();
    auto b = bytes();
    if (index == count) {
        require(!event.actions.empty(), "New events need an action");
        ++count;
        b.insert(b.begin() + p, 24, 0);
        put(b, 180, count);
        put(b, table, count);
        put(b, p + 4, get(b, table + 4));
        put(b, p + 8, get(b, table + 8));
    }
    put(b, p, event.flags);
    put(b, p + 12, event.interval);
    put(b, p + 16, event.delay);
    auto replace = [&](const std::vector<Record> &rows, int col, int length, size_t base) {
        int old = b[p + length], n = int(rows.size());
        size_t at = table + 12 + 24 * size_t(count) + 32 * (base + get(b, p + col));
        if (n > old)
            b.insert(b.begin() + at, 32 * (n - old), 0);
        else if (n < old)
            b.erase(b.begin() + at, b.begin() + at + 32 * (old - n));
        for (auto &record : rows)
            for (auto v : record) {
                put(b, at, uint32_t(v));
                at += 4;
            }
        b[p + length] = static_cast<unsigned char>(n);
        put(b, table + col, get(b, table + col) - old + n);
        for (int i = index + 1; i < count; ++i) {
            auto q = table + 12 + 24 * size_t(i) + col;
            put(b, q, get(b, q) - old + n);
        }
    };
    replace(event.actions, 8, 22, get(b, table + 4));
    replace(event.triggers, 4, 21, 0);
    commit(std::move(b));
}
} // namespace editor
