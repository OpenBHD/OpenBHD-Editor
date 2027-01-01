#include "../src/view.hpp"
#include "../src/campaign.hpp"
#include "../src/document.hpp"
#include "../src/platform.hpp"
#include <algorithm>
#include <cassert>
#include <iostream>
#include <sstream>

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
        std::cout << code << " imported and picked in both views\n";
    }
}
