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
    const auto i =
        std::find_if(d.objects().begin(), d.objects().end(), [](auto &o) { return o.partition != 2; });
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
int main(int argc, char **argv) {
    auto folder = fs::temp_directory_path() / ("openbhd-doc-" + std::to_string(std::random_device{}()));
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
