#include "profile.hpp"
#include "interface.hpp"
#include <chrono>
#include <cstdio>
#include <numeric>

namespace {
std::string decimals(double n) {
    char buffer[64];
    std::snprintf(buffer, sizeof buffer, "%.2f", n);
    return buffer;
}
constexpr int width = 900, height = 576;
} // namespace

void Profile::open(View &scene, const editor::Document &mission, int selection) {
    view = &scene;
    doc = &mission;
    selected = selection;
    frames = 0;
    paused = false;
    preview = {640, 360, std::vector<uint32_t>(640 * 360)};
}

void Profile::sample() {
    // One moving frame per UI pass. Always restore the user's camera,
    // including on allocation failures or a cancelled benchmark.
    struct Restore {
        View &v;
        double yaw;
        bool top, split, minimap;
        ~Restore() {
            v.yaw = yaw;
            v.top = top;
            v.split = split;
            v.minimap = minimap;
        }
    } restore{*view, view->yaw, view->top, view->split, view->minimap};
    view->top = view->split = view->minimap = false;
    using Clock = std::chrono::steady_clock;
    if (frames == 0) {
        view->yaw -= 360. / count;
        view->draw(preview, 0, 0, 640, 360, *doc, selected);
    }
    view->yaw = restore.yaw + frames * (360. / count);
    auto start = Clock::now();
    view->draw(preview, 0, 0, 640, 360, *doc, selected);
    times[frames++] = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

void Profile::draw(Canvas &c, const Palette &p) {
    if (!running())
        return;
    if (sampling())
        sample();
    originX = (c.w - width) / 2;
    originY = (c.h - height) / 2;
    auto rect = [&](int x, int y, int w, int h, uint32_t color) {
        int a = std::max(0, x + originX), b = std::min(c.w, x + originX + w);
        if (a >= b)
            return;
        for (int j = std::max(0, y + originY); j < std::min(c.h, y + originY + h); j++)
            std::fill_n(c.pixels.data() + j * c.w + a, b - a, color);
    };
    auto text = [&](int x, int y, const std::string &s, uint32_t color, bool bold = false) {
        c.text(originX + x, originY + y, s, color, bold);
    };
    rect(0, 0, width, height, p.line);
    rect(1, 1, width - 2, height - 2, p.panel);
    rect(1, 1, width - 2, 34, p.field);
    text(14, 10, "Viewport benchmark", p.text, true);
    text(188, 10, "CPU rasterizer     640 x 360     One orbit", p.muted);
    text(width - 26, 10, "×", p.text, true);
    if (originX >= 0 && originY >= 0) {
        for (int j = 0; j < 360; j++)
            std::copy_n(preview.pixels.data() + 640 * j, 640,
                        c.pixels.data() + (originY + j + 46) * c.w + originX + 12);
    }
    auto sorted = times;
    std::sort(sorted.begin(), sorted.begin() + frames);
    double mean =
        frames ? std::accumulate(sorted.begin(), sorted.begin() + frames, 0.) / frames : 0.;
    double peak = frames ? sorted[frames - 1] : 0.;
    int y = 51;
    auto row = [&](const std::string &name, const std::string &s) {
        text(672, y, name, p.muted);
        text(882 - c.width(s, true), y, s, p.text, true);
        y += 24;
    };
    text(672, y, frames == count ? "Complete" : paused ? "Paused" : "Measuring", p.accent, true);
    y += 28;
    row("Frames", to_string(frames) + " of " + to_string(count));
    row("Mean", decimals(mean) + " ms");
    row("95th percentile", decimals(frames ? sorted[(frames * 95 - 1) / 100] : 0) + " ms");
    row("Slowest", decimals(peak) + " ms");
    row("Above 33.3 ms", to_string(std::count_if(times.begin(), times.begin() + frames,
                                                 [](double ms) { return ms > 1000. / 30; })));
    rect(672, y + 4, 210, 1, p.line);
    y += 20;
    int totals[4] = {};
    for (auto &o : doc->objects())
        ++totals[o.partition];
    row("Mission objects", to_string(doc->objects().size()));
    const char *names[] = {"Vehicles", "Scenery", "Markers", "People"};
    for (int i = 0; i < 4; i++) {
        row(names[i], to_string(totals[i]));
        rect(672, y - 6, 210, 3, p.field);
        if (!doc->objects().empty())
            rect(672, y - 6, 210 * totals[i] / int(doc->objects().size()), 3, p.accent);
        y += 6;
    }
    text(672, y + 2, "Editor timing only", p.muted);
    const double scale = std::max(50., std::ceil(peak / 10.) * 10);
    text(12, 416, "Frame time", p.text, true);
    text(115, 416, to_string(int(scale)) + " ms scale", p.muted);
    rect(12, 438, 870, 78, p.field);
    for (int i = 0; i < frames; ++i) {
        int bar = std::max(1, int(times[i] * 76 / scale));
        rect(16 + i * 12, 515 - bar, 10, bar, p.accent);
    }
    rect(12, 515 - int(1000. / 30 * 76 / scale), 870, 1, p.muted);
    text(704, 416, "Reference line   33.3 ms", p.muted);
    text(12, 540, "Space   Pause or resume       R   Run again       Esc   Close", p.muted);
    auto button = [&](int x, const std::string &label, bool enabled = true) {
        rect(x, 532, 86, 30, p.line);
        rect(x + 1, 533, 84, 28, p.field);
        text(x + 43 - c.width(label) / 2, 539, label, enabled ? p.text : p.muted);
    };
    button(610, paused ? "Resume" : "Pause", frames < count);
    button(703, "Run again");
    button(796, "Close");
    if (sampling()) {
        SDL_Event tick{};
        tick.type = SDL_EVENT_WINDOW_EXPOSED;
        if (!SDL_PushEvent(&tick))
            paused = true;
    }
}
void Profile::event(const SDL_Event &e) {
    if (!running())
        return;
    SDL_Keycode key = 0;
    if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat)
        key = e.key.key;
    if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) {
        int x = int(e.button.x) - originX, y = int(e.button.y) - originY;
        if (x >= width - 35 && x < width && y >= 0 && y < 34)
            key = SDLK_ESCAPE;
        if (y >= 532 && y < 562) {
            if (x >= 610 && x < 696)
                key = SDLK_SPACE;
            if (x >= 703 && x < 789)
                key = SDLK_R;
            if (x >= 796 && x < 882)
                key = SDLK_ESCAPE;
        }
    }
    if (key == SDLK_ESCAPE) {
        *this = Profile{};
        return;
    }
    if (key == SDLK_SPACE && frames < count)
        paused = !paused;
    if (key == SDLK_R) {
        paused = false;
        frames = 0;
    }
}
