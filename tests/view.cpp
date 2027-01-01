#include "../src/view.hpp"
#include "../src/campaign.hpp"
#include "../src/document.hpp"
#include "../src/platform.hpp"
#include <algorithm>
#include <cassert>
#include <iostream>
#include <sstream>

static void cameraChecks(Canvas &canvas, const editor::Document &doc) {
    View v;
    v.focus(5, 12, 3);
    v.split = v.dual = true;
    auto draw = [&] { v.draw(canvas, 10, 10, 699, 459, doc, -1); };
    draw();
    assert(v.divider() == 358 && &v.cameraAt(357, 200) == &v);
    auto &b = v.cameraAt(535, 200);
    assert(&b != &v && b.x == v.x && b.yaw == v.yaw + 90);
    b.focus(20, 21, 22);
    b.distance = 17;
    b.top = true;
    draw();
    assert(v.point(535, 239).first == 20 && v.x == 5);
    assert(v.distance == 40 && !v.top);
    v.reverse = true;
    draw();
    assert(v.divider() == 358 && &v.cameraAt(535, 200) == &v);
    assert(v.point(184, 239).first == 20);
    v.swapCameras();
    draw();
    assert(v.x == 20 && v.top && v.distance == 17 && v.cameraAt(184, 239).x == 5);
    v.swapCameras();
    v.horizontal = true;
    draw();
    assert(v.divider() == 238 && v.cameraAt(200, 100).x == 20);
    assert(&v.cameraAt(200, 300) == &v);
    v.dual = false;
    draw();
    assert(v.point(359, 124).second == 12);
    v.split = false;
    draw();
    v.split = v.dual = true;
    draw();
    assert(v.cameraAt(200, 100).x == 20);
    v.draw(canvas, 10, 10, 300, 200, doc, -1);
    assert(&v.cameraAt(200, 100) == &v);
    v.minimap = true;
    v.miniSize = 360;
    draw();
    assert(v.inMap(698, 251) && !v.inMap(698, 250));
    v.miniSize = 96;
    draw();
    assert(v.inMap(603, 346) && !v.inMap(602, 346));
    assert(v.cameraAt(200, 100).distance == 17);
}

int main(int argc, char **argv) {
    View v;
    editor::Document d;
    Canvas canvas{720, 480, std::vector<uint32_t>(720 * 480, 0xff000000)};
    std::istringstream broken("BHD1");
    try {
        v.loadStream(broken);
        return 1;
    } catch (const std::runtime_error &) {
    }
    v.draw(canvas, 10, 10, 700, 460, d, -1);
    assert(canvas.pixels.front() == 0xff000000 && v.pick(0, 0) == -1);
    cameraChecks(canvas, d);
    editor::Document library;
    assert(importLooseScene({}, d, library, v).empty());
    if (argc == 1)
        return 0;
    for (auto code : {"BH01", "TS03"}) {
        if (!importCampaign(argv[1], code, d, v))
            return 1;
        auto &objects = d.objects();
        auto it = std::find_if(objects.begin(), objects.end(),
                               [](const auto &o) { return o.type == 6001; });
        if (it == objects.end())
            return 1;
        auto raw = d.bytes();
        View loose;
        assert(importLooseScene(argv[1], d, library, loose) == code);
        assert(library.bytes() == raw && d.bytes() == raw && loose.groundMaterial);
        assert(v.ground(it->x, it->y) == loose.ground(it->x, it->y));
        assert(v.groundColor(int(it->x), int(it->y)) ==
               loose.groundColor(int(it->x), int(it->y)));
        assert(v.water == loose.water);

        // A custom title and case changes in the terrain key are legal.
        editor::Document edited;
        raw[4] = '!';
        for (size_t i = 68; i < 84 && raw[i]; ++i)
            if (raw[i] >= 'a' && raw[i] <= 'z')
                raw[i] -= 'a' - 'A';
        edited.loadBytes(raw);
        assert(importLooseScene(argv[1], edited, library, loose) == code);
        assert(edited.bytes() == raw && library.bytes() == d.bytes());

        // An unknown terrain must leave an already open scene untouched.
        raw[68] = '?';
        edited.loadBytes(raw);
        loose.x = 23;
        assert(importLooseScene(argv[1], edited, library, loose).empty());
        assert(loose.x == 23 && library.bytes() == d.bytes());
        v.focus(it->x, it->y, it->z);
        for (bool top : {false, true}) {
            v.top = top;
            v.draw(canvas, 10, 10, 700, 460, d, int(it - objects.begin()));
            assert(v.pick(360, 240) == it - objects.begin());
            assert(v.pick(710, 470) == -1);
            assert(canvas.pixels[9 * 720 + 9] == 0xff000000);
            if (top)
                assert(v.point(360, 240) == std::make_pair(it->x, it->y));
        }
        v.top = false;
        v.split = v.dual = true;
        for (bool reverse : {false, true}) {
            v.reverse = reverse;
            v.draw(canvas, 10, 10, 699, 460, d, int(it - objects.begin()));
            for (int px : {184, 535})
                assert(v.pick(px, 240) == it - objects.begin());
            assert(v.pick(v.divider(), 240) == -1);
            v.swapCameras();
        }
        v.split = v.dual = v.reverse = false;
        std::cout << code << " imported and picked in both views\n";
    }
}
