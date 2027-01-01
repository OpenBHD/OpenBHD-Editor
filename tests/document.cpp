#include "../src/document.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <random>
#include <stdexcept>
namespace fs = std::filesystem;
using editor::Document;
static void check(bool ok) {
    if (!ok)
        throw std::runtime_error("Document check failed");
}
template <class F> void reject(F fn) {
    try {
        fn();
    } catch (const std::runtime_error &) {
        return;
    }
    throw std::runtime_error("Invalid operation accepted");
}
static void exercise(Document &d, const fs::path &path) {
    auto original = d.bytes();
    const auto i = std::find_if(d.objects().begin(), d.objects().end(),
                                [](auto &o) { return o.partition != 2; });
    check(i != d.objects().end());
    size_t index = i - d.objects().begin();
    auto o = *i;
    auto last = std::find_if(d.objects().rbegin(), d.objects().rend(),
                             [](auto &obj) { return obj.partition != 2; });
    size_t second = d.objects().size() - 1 - size_t(last - d.objects().rbegin());
    if (second != index) {
        editor::Selection group{second, index};
        auto copy = d.duplicate(group);
        check(copy.size() == 2 && copy[0] != copy[1] &&
              d.objects()[copy[0]].id != d.objects()[copy[1]].id);
        check(d.objects()[copy[1]].type == o.type && d.objects()[copy[1]].x == o.x + 2);
        d.erase(copy);
        check(d.bytes() == original);
        d.undo();
        d.undo();
        check(!d.dirty() && !d.canUndo());
    }
    d.save(path);
    Document other;
    other.load(path);
    check(other.bytes() == original && !other.dirty());
    reject([&] { d.edit(index, NAN, 0, 0, 0); });
    reject([&] { d.edit(index, 0, 32768, 0, 0); });
    reject([&] { d.erase(d.objects().size()); });
    reject([&] { d.paste(); });
    reject([&] {
        auto b = original;
        b.pop_back();
        d.loadBytes(std::move(b));
    });
    reject([&] {
        auto b = original;
        b[167] = 255;
        d.loadBytes(std::move(b));
    });
    check(!d.dirty() && !d.canUndo());
    d.copy(index);
    d.edit(index, -100.25, 51.5, 2.75, -10);
    check(d.dirty() && d.objects()[index].heading == -10);
    size_t clone = d.paste(1.5);
    check(d.objects()[clone].x == o.x + 1.5 && d.objects()[clone].id != o.id);
    auto edited = d.bytes();
    d.erase(clone);
    d.undo();
    check(d.bytes() == edited);
    d.undo();
    d.undo();
    check(!d.dirty() && d.bytes() == original);
    d.redo();
    d.redo();
    check(d.bytes() == edited);
    reject([&] { d.save(path.parent_path() / "bad.pff"); });
    check(d.dirty());
    d.save(path);
    other.load(path);
    check(other.bytes() == edited && !d.dirty());
    d.undo();
    check(d.dirty());
    d.duplicate(index);
    check(!d.canRedo());
}
static void properties(Document &doc) {
    using P = editor::Property;
    const auto original = doc.bytes();
    struct Case {
        P key;
        size_t row, offset, width;
        int64_t low, high;
    };
    const Case cases[] = {
        {P::Team, 0, 67, 1, 0, 255},
        {P::Stance, 1, 67, 1, 0, 255},
        {P::Group, 0, 72, 1, 0, 127},
        {P::Route, 0, 73, 1, 0, 127},
        {P::Waypoint, 2, 74, 1, 0, 255},
        {P::Radius, 0, 28, 2, 0, 65535},
        {P::Alert, 0, 66, 1, 0, 255},
        {P::Fov, 0, 56, 2, 0, 65535},
        {P::AttackDistance, 0, 156, 2, 0, 65535},
        {P::Advancement, 0, 152, 2, -32768, 32767},
        {P::Attributes, 0, 12, 4, 0, UINT32_MAX},
        {P::RemoveIfMore, 0, 68, 1, 0, 255},
        {P::RemoveIfLess, 0, 69, 1, 0, 255},
    };
    for (const auto &item : cases) {
        auto set = [&](double value) { doc.editProperty(item.row, item.key, value); };
        reject([&] { set(item.low - 1); });
        reject([&] { set(item.high + 1); });
        reject([&] { set(1.25); });
        reject([&] { set(NAN); });
        reject([&] { set(INFINITY); });
        set(0);
        check(!doc.canUndo());
        for (auto value : {item.high, item.low}) {
            auto expected = original;
            for (size_t byte = 0; byte < item.width; ++byte)
                expected[616 + 176 * item.row + item.offset + byte] =
                    static_cast<unsigned char>(uint32_t(value) >> (8 * byte));
            set(value);
            check(doc.bytes() == expected && doc.property(item.row, item.key) == value);
        }
        doc.undo();
        doc.undo();
        check(!doc.canUndo() && doc.bytes() == original);
    }
    reject([&] { doc.editProperty(1, P::Team, 1); });
    reject([&] { doc.editProperty(0, P::Stance, 1); });
    reject([&] { doc.editProperty(3, P::Team, 1); });
    reject([&] { doc.editProperty(0, static_cast<P>(200), 1); });
    check(!doc.dirty() && !doc.canUndo());
    doc.duplicate(2);
    const size_t first = 616 + 4 * 176 + 136, second = first + 136;
    auto swapped = [&](unsigned a, unsigned b) {
        check(doc.bytes()[first + 8] == a && doc.bytes()[first + 12] == b);
    };
    doc.editProperty(2, P::Waypoint, 2);
    swapped(2, 1);
    doc.editProperty(2, P::Waypoint, 1);
    swapped(1, 2);
    doc.editProperty(2, P::Route, 2);
    swapped(2, 0);
    check(doc.bytes()[first + 4] == 1 && doc.bytes()[second + 4] == 1 &&
          doc.bytes()[second + 8] == 1);
    doc.undo();
    swapped(1, 2);
    doc.redo();
    swapped(2, 0);
    for (int n = 1; n < 32; ++n)
        doc.duplicate(3);
    const auto full = doc.bytes();
    reject([&] { doc.editProperty(2, P::Route, 1); });
    check(doc.bytes() == full && doc.objects()[2].route == 2);
    doc.loadBytes(original);
}
static void missionTools(Document &doc, const fs::path &path) {
    const auto original = doc.bytes();
    check(doc.starts() == editor::Selection{1} && !doc.coop());
    reject([&] { doc.setStarts(0); });
    reject([&] { doc.setStarts(5); });
    reject([&] { doc.setStarts(2, 0); });
    reject([&] { doc.setStarts(2, NAN); });
    reject([&] { doc.setStarts(2, 101); });
    reject([&] { doc.blank(std::string(32, 'A')); });
    reject([&] { doc.blank(std::string("a\0b", 3)); });
    reject([&] { doc.blank("\xc4\x80"); });
    check(!doc.canUndo() && doc.bytes() == original);
    auto slots = doc.setStarts(4);
    check(doc.coop() && slots == editor::Selection({1, 2, 3, 4}));
    check(doc.objects()[2].x == -1.5 && doc.objects()[3].x == 1.5 && doc.objects()[4].y == -1.5 &&
          doc.objects()[4].id == 9997);
    const auto route = 616 + 6 * 176 + 136;
    check(doc.bytes()[route + 8] == 4);
    auto full = doc.bytes();
    doc.undo();
    check(!doc.dirty() && doc.bytes() == original);
    doc.redo();
    check(doc.bytes() == full);
    doc.setStarts(2);
    doc.setStarts(1);
    check(doc.bytes() == original);
    doc.edit(1, 0, 0, 2, 90);
    doc.setStarts(2, 3.5);
    check(doc.objects()[2].x == 0 && doc.objects()[2].y == 3.5 && doc.objects()[2].z == 2);
    doc.edit(1, 32767, 0, 0, 0);
    auto before = doc.bytes();
    reject([&] { doc.setStarts(4); });
    check(doc.bytes() == before && doc.starts().size() == 2);
    doc.loadBytes(original);

    editor::Record rectangle{7, -17, 8, 2, 4, 0, 0, 1};
    editor::Record volume{8, INT32_MIN, INT32_MAX, 0, 4, 1, 2, 2};
    reject([&] { doc.area(-1); });
    reject([&] { doc.replaceArea(1, rectangle); });
    doc.replaceArea(0, rectangle);
    check(doc.areas() == 1 && doc.area(0) == rectangle);
    reject([&] { doc.replaceArea(1, rectangle); });
    doc.replaceArea(1, volume);
    check(doc.areas() == 2 && doc.area(1) == volume);
    volume[6] = 1;
    reject([&] { doc.replaceArea(1, volume); });
    volume[6] = 7;
    doc.replaceArea(1, volume);
    check(doc.area(1) == volume);
    doc.undo();
    check(doc.area(1)[6] == 2);
    auto blank = doc.blank("Caf\xc3\xa9");
    check(blank.dirty() && !blank.canUndo() && !blank.canPaste() && !blank.coop());
    check(blank.areas() == 0 && blank.events() == 1 && blank.eventData(0).actions.empty());
    check(blank.title() == "Caf\xc3\xa9" && blank.bytes()[7] == 233);
    check(blank.objects().size() == 1 && blank.objects()[0].type == 6001);
    auto added = blank.insertFrom(doc, 2, 10, 20, 5);
    check(added == 1 && blank.objects()[added].x == 10 && blank.objects()[added].route == 1);
    check(blank.bytes()[616 + 2 * 176 + 136 + 8] == 1);
    blank.insertFrom(doc, 0, 3, 4, 1);
    check(blank.starts() == editor::Selection{1});
    blank.save(path);
    Document loaded;
    loaded.load(path);
    check(!loaded.dirty() && loaded.bytes() == blank.bytes());
    doc.undo();
    doc.undo();
    check(doc.bytes() == original && !doc.canUndo());

    Document empty;
    reject([&] { empty.blank("New"); });
    reject([&] { empty.setStarts(1); });
    reject([&] { empty.insertFrom(doc, 0, 1, 2, 3); });
    reject([&] { empty.replaceArea(0, rectangle); });
}

static void markers(Document &doc) {
    const auto original = doc.bytes();
    editor::Marker m;
    m.slot = 3;
    reject([&] { doc.placeMarker(doc, m, 0, 0, 0); });
    m.slot = 2;
    m.heading = -90;
    auto index = doc.placeMarker(doc, m, 10, 11, 12);
    check(doc.starts().size() == 2 && doc.coop() && doc.objects().at(index).heading == -90);
    doc.undo();
    check(doc.bytes() == original && !doc.canUndo());
    m.kind = editor::Marker::Waypoint;
    m.route = 124;
    m.radius = 65535;
    m.loop = false;
    index = doc.placeMarker(doc, m, 14, 5, 0);
    check(doc.objects()[index].waypoint == 0 && doc.objects()[index].route == 124);
    check(doc.property(index, editor::Property::Radius) == 65535 && !doc.routeLoops(124));
    m.loop = true;
    index = doc.placeMarker(doc, m, 16, 5, 0);
    check(doc.routeLoops(124) && doc.objects()[index].waypoint == 1);
    doc.undo();
    check(!doc.routeLoops(124));
    doc.undo();
    m.route = 125;
    reject([&] { doc.placeMarker(doc, m, 0, 0, 0); });
    m.kind = editor::Marker::Destination;
    auto bytes = original;
    bytes[616 + 352] = 200;
    Document library;
    library.loadBytes(bytes);
    m.number = 42;
    m.effect = "smoke";
    index = doc.placeMarker(library, m, 0, 0, 0);
    check(doc.destinationEffect(index) == "smoke" && doc.objects()[index].waypoint == 42);
    reject([&] { doc.placeMarker(library, m, 0, 0, 0); });
    m.number = 43;
    m.effect = std::string(32, 'a');
    reject([&] { doc.placeMarker(library, m, 0, 0, 0); });
    doc.undo();
    check(doc.bytes() == original && !doc.canUndo());
}

int main(int argc, char **argv) {
    auto folder =
        fs::temp_directory_path() / ("openbhd-doc-" + std::to_string(std::random_device{}()));
    check(fs::create_directory(folder));
    auto path = folder / "copy.bms";
    Document doc;
    std::vector<unsigned char> b(616 + 176 * 3 + 20096 + 16);
    b[0] = 'B';
    b[1] = 'M';
    b[2] = 'S';
    b[3] = 17;
    b[164] = 1;
    b[172] = 2;
    b[616 + 176] = 113;
    b[617 + 176] = 23; // 6001
    b[616 + 352] = 117;
    b[617 + 352] = 23; // 6005
    b[616 + 352 + 73] = 1;
    auto route = 616 + 528 + 136;
    b[route + 4] = 1;
    b[route + 8] = 1;
    doc.loadBytes(b);
    markers(doc);
    properties(doc);
    missionTools(doc, path);
    reject([&] { doc.copy(editor::Selection{0, 1}); });
    reject([&] { doc.erase(editor::Selection{0, 1}); });
    reject([&] { doc.transform({0, 0}, 1, 2, 3); });
    reject([&] { doc.transform({0, 1}, 1, 2, 3, INFINITY); });
    check(doc.bytes() == b && !doc.canUndo());
    auto clone = doc.duplicate(0);
    editor::Selection pair{clone, 0};
    doc.copy(pair);
    doc.transform(pair, 3, 2, -1, 90);
    check(doc.objects()[clone].x == 4 && doc.objects()[clone].y == 1 &&
          doc.objects()[clone].heading == 90);
    check(doc.objects()[0].x == 4 && doc.objects()[0].y == 3 && doc.objects()[0].z == -1);
    doc.erase(pair);
    auto pasted = doc.pasteGroup(1, 0, 0);
    check(doc.objects()[pasted[0]].x == 3 && doc.objects()[pasted[1]].x == 1);
    doc.undo();
    doc.undo();
    doc.undo();
    doc.undo();
    check(doc.bytes() == b && !doc.canUndo());
    doc.loadBytes(b);
    reject([&] { doc.erase(1); });
    reject([&] { doc.duplicate(1); });
    doc.duplicate(2);
    check(doc.objects()[3].waypoint == 1 && doc.bytes()[route + 176 + 4] == 2 &&
          doc.bytes()[route + 176 + 12] == 2);
    doc.undo();
    exercise(doc, path);
    for (int i = 1; i < argc; i++) {
        doc.load(argv[i]);
        exercise(doc, path);
    }
    fs::remove(path);
    fs::remove(folder);
    std::cout << "Document checks passed. External missions tested " << argc - 1 << '\n';
}
