// Run with SDL_VIDEODRIVER=dummy or a private display.
#include "../src/platform.hpp"
#include <cassert>

struct WindowTest final : App {
    int frames = 0;
    void draw(Canvas &c) override {
        ++frames;
        assert(c.w > 0 && c.h > 0);
        assert(c.width("OpenBHD") > 15);
        c.text(-2, -1, "Editor", 0xffffff);
        c.text(c.w - 1, c.h - 2, "test", 0xffffff, true);
        bool painted = false;
        for (auto pixel : c.pixels)
            painted |= (pixel & 0xffffff) != 0;
        assert(painted);
        SDL_Event close{};
        close.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
        if (!SDL_PushEvent(&close))
            requestQuit();
    }
    void event(const SDL_Event &) override {}
    bool dirty() const override { return false; }
    bool save() override { assert(false); return false; }
    void opened(const std::string &) override { assert(false); }
    bool savedAs(const std::string &) override { assert(false); return false; }
};

int main() {
    WindowTest app;
    int status = run(app, "OpenBHD platform test");
    assert(app.frames >= 1 && !SDL_WasInit(SDL_INIT_VIDEO));
    return status;
}
