#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <iosfwd>
#include <memory>
#include <tuple>
#include <utility>
#include <vector>
namespace editor {
class Document;
}
struct Canvas;
struct SceneData;
struct Land;

class View {
    friend class ModelViewer;
    friend class Paint;
    friend class Navigation;
    struct GroundSample {
        uint32_t color=0xffffffff;
        float level=0;
    };
    std::vector<GroundSample> sampleCache;
    int sampleX=0,sampleY=0,sampleStep=0;
    double sampleWater=0;
    uint64_t sampleRevision=0;
    friend class AuxiliaryView;
    friend class Areas;
    friend class WeatherPanel;
    using Atmosphere = std::function<void(Canvas &, const View &, double, double)>;
    std::shared_ptr<Atmosphere> atmosphere;
    void setAtmosphere(std::shared_ptr<Atmosphere> next) {
        if (atmosphere != next) {
            atmosphere = std::move(next);
            cached = false;
        }
    }
    std::shared_ptr<SceneData> data;
    std::shared_ptr<Land> land;
    double defaultWater = 0;
    bool updated(bool);
    double soil(int, int) const;
    int left = 0, upper = 0, w = 0, h = 0;
    std::vector<int> ids;
    std::vector<float> depth;
    using Geometry = std::tuple<double, double, double, int, int, int,int>;
    std::vector<Geometry> geometry;
    std::array<double, 17> camera{};
    bool cached = false;
    int cachedBackend = -1;
    std::shared_ptr<View> other;
    int mapX = 0, mapY = 0, mapSize = 0;
    double mapScale = 1;
    void overview(Canvas &, const editor::Document &, int);
    void render(Canvas &, int, int, int, int, const editor::Document &, int);

  public:
    double x = 0, y = 0, z = 0, yaw = 30, pitch = 24, distance = 40, water = 0;
    int spacing = 10;
    std::function<uint32_t(int,int,uint32_t)> groundMaterial;
    bool top = false, wire = false, grid = false, markers = true;
    bool minimap = false, split = false;
    int mapCorner = 0;
    bool show[4] = {true, true, true, true};
    bool inMap(int px, int py) const {
        return minimap && px >= mapX && px < mapX + mapSize && py >= mapY && py < mapY + mapSize;
    }
    void loadLand(const std::filesystem::path &);
    std::vector<unsigned char> landBytes() const;
    void saveLand(const std::filesystem::path &);
    bool landDirty() const;
    bool brush(double east, double north, double radius, double delta);
    bool setWater(double meters);
    bool undoLand();
    bool redoLand();
    void setDetail(const std::vector<uint8_t>&, int, double, double);
    double splitRatio = .5;
    bool horizontal = false;
    int divider() const {return horizontal?upper+h:left+w;}
    void loadStream(std::istream &);
    void load(const std::filesystem::path &path);
    void focus(double east, double north, double height) {
        x = east;
        y = north;
        z = height;
    }
    bool project(double east,double north,double height,int &px,int &py) const;
    int pick(int px, int py) const;
    uint32_t groundColor(int,int,bool layered=true) const;
    double ground(double east, double north) const;
    std::pair<double, double> point(int px, int py) const;
    void draw(Canvas &, int, int, int, int, const editor::Document &, int selected);
};
