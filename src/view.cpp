#include "view.hpp"
#include "surface.hpp"
#include "renderer.hpp"
#include "document.hpp"
#include "land.hpp"
#include "platform.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <map>
#include <stdexcept>

namespace {
using Color = std::uint32_t;
struct Vertex {
    float x, y, z, u, v, texture, color, light;
};
struct Screen {
    float x, y, d, u, v;
};
constexpr double rad = .017453292519943295;
constexpr int cells = 1024 * 1024;
using surface::tint;
struct Lens {
    double c, s, l, t, f, u, v, dist;
    Lens(const View &a, int w, int h)
        : c(a.top ? 1 : std::cos(a.yaw * rad)), s(a.top ? 0 : std::sin(a.yaw * rad)),
          l(a.top ? 0 : std::cos(a.pitch * rad)), t(a.top ? 1 : std::sin(a.pitch * rad)),
          f(h * .81), u(w * .5), v(h * .5), dist(std::max(1., a.distance)) {}
    Screen camera(double dx, double dy, double dz, float a = 0, float b = 0) const {
        double along = s * dx + c * dy;
        return {float(dx * c - dy * s), float(along * t + dz * l), float(dist + l * along - t * dz),
                a, b};
    }
};
} // namespace
struct SceneData {
    int side = 0, ox = 0, oy = 0, wx = 0, wy = 0;
    std::vector<int> sectors;
    std::vector<uint16_t> heights;
    std::vector<Color> colors, atlas;
    float detailScale = 0;
    std::map<int, std::vector<Vertex>> meshes;
    std::map<int, float> radius;
    int index(int east, int north) const {
        auto sector = [&](int k, int origin, int wrap) {
            int i = (k < 0 ? (k - 511) / 512 : k / 512) - origin;
            return wrap ? (i % side + side) % side : std::clamp(i, 0, side - 1);
        };
        int q = sectors[sector(-north, oy, wy) * side + sector(east, ox, wx)];
        if (q <= 0 || q > 4)
            return -1;
        return ((-north & 511) + 512 * ((q - 1) % 2)) * 1024 + (east & 511) + 512 * ((q - 1) / 2);
    }
    double height(int a, int b) const {
        int i = index(a, b);
        return i < 0 ? 0 : heights[i] / 256.;
    }
};

void View::load(const std::filesystem::path &path) {
    std::ifstream file(path, std::ios::binary);
    loadStream(file);
}

void View::loadStream(std::istream &file) {
    auto world = std::make_shared<SceneData>();
    auto check = [](bool ok) {
        if (!ok)
            throw std::runtime_error("Invalid editor scene stream");
    };
    auto read = [&](auto *p, size_t n) {
        check(bool(file.read(reinterpret_cast<char *>(p), n * sizeof(*p))));
    };
    auto number = [&]() {
        int n;
        read(&n, 1);
        return n;
    };
    auto array = [&](auto &a, size_t n) {
        a.resize(n);
        if (n)
            read(a.data(), n);
    };
    check(number() == 0x31444842);
    auto &a = *world;
    a.side = number();
    a.ox = number();
    a.oy = number();
    a.wx = number();
    a.wy = number();
    check(a.side > 0 && a.side <= 1024 && std::abs(double(a.ox)) < 100000 &&
          std::abs(double(a.oy)) < 100000);
    float sea;
    read(&sea, 1);
    check(std::isfinite(sea) && std::abs(sea) < 10000);
    int images = number(), count = number();
    check(images >= 0 && images <= 1024 && count >= 0 && count <= 8192);
    array(a.sectors, size_t(a.side) * a.side);
    array(a.heights, cells);
    array(a.colors, cells);
    array(a.atlas, size_t(images) * 16384);
    for (auto &c : a.atlas)
        c = (c & 0xff00ff00) | ((c >> 16) & 255) | ((c & 255) << 16);
    int budget = 8000000;
    while (count--) {
        int type = number(), n = number();
        check(n >= 0 && n % 3 == 0 && n <= budget && !a.meshes.count(type));
        budget -= n;
        auto &mesh = a.meshes[type];
        array(mesh, n);
        auto &radius = a.radius[type];
        for (auto &v : mesh) {
            check(std::abs(v.x) < 1e5 && std::abs(v.y) < 1e5 && std::abs(v.z) < 1e5 &&
                  std::abs(v.u) < 1e6 && std::abs(v.v) < 1e6 && v.texture >= -1 &&
                  v.texture == std::floor(v.texture) && v.texture < images && v.color >= 0 && v.color <= 16777215 &&
                  std::abs(v.light) < 3);
            radius = std::max(radius, v.x * v.x + v.y * v.y + v.z * v.z);
        }
        radius = std::sqrt(radius) + .01f;
    }
    cached = false;
    other.reset();
    parked.reset();
    independent = false;
    sampleCache.clear();
    data = world;
    groundMaterial = {};
    setAtmosphere({});
    land.reset();
    defaultWater = water = sea;
}

// Append one tile of centered relief to the immutable scene atlas. Downsample
// the installed map once, before either renderer uploads or caches a frame.
void View::setDetail(const std::vector<uint8_t>& pixels,int size,double mean,double repeat) {
    if (!data || data->detailScale || size<=0 || size>2048 || pixels.size()!=size_t(size)*size ||
        !(mean>=0 && mean<=255 && repeat>=1 && repeat<=1024) || data->atlas.size()>1020*16384)
        return;
    data->detailScale=float(256/repeat);
    auto offset=data->atlas.size();
    data->atlas.resize(offset+65536);
    for(int y=0;y<256;++y) for(int x=0;x<256;++x) {
        int i=x*size/256,j=y*size/256;
        int sum=0,count=0;
        for(int v=j;v<std::max(j+1,(y+1)*size/256);++v)
            for(int u=i;u<std::max(i+1,(x+1)*size/256);++u){
                sum+=pixels[v*size+u];++count;
            }
        data->atlas[offset+y*256+x]=uint32_t(std::clamp(128.+double(sum)/count-mean,0.,255.));
    }
    cached=false;
}

#include "routes_ui_lines.inl"

int View::pick(int px, int py) const {
    if (inMap(px, py))
        return -1;
    if (inOther(px, py))
        return other->pick(px, py);
    px -= left;
    py -= upper;
    return px >= 0 && px < w && py >= 0 && py < h ? ids[py * w + px] : -1;
}

double View::ground(double a, double b) const {
    if (!data || !(std::abs(a) < 1e8 && std::abs(b) < 1e8))
        return water;
    int i = int(std::floor(a)), j = int(std::floor(b));
    double u = a - i, v = b - j;
    auto at = [&](int k) { return (1 - u) * soil(i, k) + u * soil(i + 1, k); };
    return std::max(water, (1 - v) * at(j) + v * at(j + 1));
}
std::pair<double, double> View::point(int px, int py) const {
    if (inMap(px, py))
        return {x + (px - mapX - mapSize / 2) * mapScale, y - (py - mapY - mapSize / 2) * mapScale};
    if (inOther(px, py))
        return other->point(px, py);
    if (h <= 0)
        return {x, y};
    Lens m(*this, w, h);
    double r = (px - left - m.u) / m.f, b = (m.v - py + upper) / m.f;
    auto at = [&](double d) {
        double f = m.l * (d - m.dist) + b * d * m.t;
        return std::make_pair(x + f * m.s + r * d * m.c, y + f * m.c - r * d * m.s);
    };
    if (top)
        return at(m.dist);
    double slope = m.t - b * m.l;
    if (slope <= 0)
        return at(m.dist);
    double lo = 0, hi = 0;
    for (hi = .1; hi < 1500; hi += .25 + hi * .01) {
        auto p = at(hi);
        if (z + m.dist * m.t - hi * slope < ground(p.first, p.second)) {
            for (int i = 0; i < 12; ++i) {
                double d = (lo + hi) * .5;
                auto q = at(d);
                if (z + m.dist * m.t - d * slope < ground(q.first, q.second))
                    hi = d;
                else
                    lo = d;
            }
            return at(hi);
        }
        lo = hi;
    }
    return at(m.dist);
}

void View::render(Canvas &out, int l, int t, int width, int height, const editor::Document &doc,
                  int selected) {
    int oldWidth = w, oldHeight = h;
    left = std::max(0, l);
    upper = std::max(0, t);
    w = std::max(0, std::min(width, out.w - left));
    h = std::max(0, std::min(height, out.h - upper));
    if (oldWidth != w || oldHeight != h)
        cached = false;
    if (!w || !h)
        return;
    const auto &objects = doc.objects();
    auto pose = [&](const editor::Object &o) {
        return Geometry{o.x, o.y, o.z, o.type, o.heading, o.partition,o.pitch,o.route,o.waypoint,doc.routeClosed(o.route)};
    };
    std::array<double, 18> state{double(spacing), x,
                                 y,
                                 z,
                                 top ? 0. : yaw,
                                 top ? 0. : pitch,
                                 distance,
                                 water,
                                 double(top),
                                 double(grid),
                                 double(wire),
                                 double(markers),
                                 double(selected),
                                 double(show[0]),
                                 double(show[1]),
                                 double(show[2]),
                                 double(show[3]),double(routeLines)};
    // The depth buffer is no longer needed after marker visibility is resolved.
    // Reuse its storage for the last clean image, before overlays and menus.
    static_assert(sizeof(float) == sizeof(Color));
    auto transfer = [&](bool restore) {
        for (int row = 0; row < h; row++) {
            auto *line = out.pixels.data() + (upper + row) * out.w + left;
            auto *saved = depth.data() + row * w;
            if (restore)
                std::memcpy(line, saved, w * sizeof(Color));
            else
                std::memcpy(saved, line, w * sizeof(Color));
        }
    };
    if (cachedBackend != int(preview::active())) cached=false;
    if (cached && state == camera && objects.size() == geometry.size() &&
        std::equal(objects.begin(), objects.end(), geometry.begin(),
                   [&](const auto &object, const auto &old) { return pose(object) == old; })) {
        transfer(true);
        return;
    }
    cached = false;
    ids.assign(size_t(w) * h, -1);
    depth.assign(ids.size(), 1e9f);
    Lens m(*this, w, h);
    auto pixel = [&](int i, int j) -> Color & {
        return out.pixels[(upper + j) * out.w + left + i];
    };
    for (int j = 0; j < h; j++)
        std::fill_n(&pixel(0, j), w, top ? 0x3e4744 : tint(0x779cc2, 0xe1d3b4, float(j) / h * 2));
    auto project = [&](Screen a) {
        float f = float(m.f / (top ? m.dist : a.d));
        a.x = float(m.u) + a.x * f;
        a.y = float(m.v) - a.y * f;
        return a;
    };
    int id = -1;
    Color patch[4] = {};
    const int step = distance > 160 ? 4 : distance > 70 ? 2 : 1;
    const int period = std::max(1, spacing);
    int gridX = 0, gridY = 0;
    float depths[4] = {};
    bool wet = false;
#if defined(OPENBHD_GPU) || defined(OPENBHD_GL)
    auto backend=preview::active();
#ifdef OPENBHD_GPU
    GpuScene gpu(w,h,top,m.dist,grid||!data,period,step,wire,selected,data,
                 data?&data->atlas:nullptr,data?data->detailScale:0.f);
    if (backend == preview::Backend::Vulkan && !gpu.active())
        backend = preview::tryOpenGL() ? preview::Backend::OpenGL : preview::Backend::Software;
#endif
#ifdef OPENBHD_GL
    GlScene gl(w,h,top,m.dist,grid||!data,period,step,wire,selected,data,
               data?&data->atlas:nullptr,data?data->detailScale:0.f);
    if(backend==preview::Backend::OpenGL&&!gl.active())backend=preview::Backend::Software;
#endif
#endif
    auto line = [&](int origin, float fraction) {
        const float offset = origin + fraction * step;
        return offset - period * std::floor(offset / period) < .065f * step;
    };
    auto raster = [&](Screen a, Screen b, Screen c, Color color, int tile, float light) {
#if defined(OPENBHD_GPU) || defined(OPENBHD_GL)
        if(backend!=preview::Backend::Software){
            auto point=[](Screen p){return GpuScene::Point{p.x,p.y,p.d,p.u,p.v};};
            auto add=[&](auto& pass){
              pass.add(point(a),point(b),point(c),color,tile,light,id,patch,gridX,gridY,tile==-2?depths:nullptr);
            };
#ifdef OPENBHD_GPU
            if(backend==preview::Backend::Vulkan)add(gpu);
#endif
#ifdef OPENBHD_GL
            if(backend==preview::Backend::OpenGL)add(gl);
#endif
            return;
        }
#endif
        a = project(a);
        b = project(b);
        c = project(c);
        float x0 = std::max(0.f, std::min({a.x, b.x, c.x})),
              x1 = std::min(float(w - 1), std::max({a.x, b.x, c.x}));
        float y0 = std::max(0.f, std::min({a.y, b.y, c.y})),
              y1 = std::min(float(h - 1), std::max({a.y, b.y, c.y}));
        if (!(x1 >= x0 && y1 >= y0))
            return;
        float ax = b.x - a.x, ay = b.y - a.y, bx = c.x - a.x, by = c.y - a.y;
        float area = ax * by - bx * ay;
        if (std::abs(area) < .05f)
            return;
        float inv = 1 / area;
        float ia = top ? 1 : 1 / a.d, ib = top ? 1 : 1 / b.d, ic = top ? 1 : 1 / c.d;
        const int first=int(std::ceil(x0)),last=int(x1);
        // A near-plane triangle may have a huge bounding box and touch only
        // a few pixels on each row. Bound the scan without changing coverage.
        const bool narrow=(x1-x0)*(y1-y0)>1024 && (x1-x0)*(y1-y0)>std::abs(area)*2;
        for (int j = int(std::ceil(y0)); j <= int(y1); j++) {
            int start=first,end=last;
            if(narrow){
                float lo=x1,hi=x0;
                auto edge=[&](const Screen& p,const Screen& q) {
                    if (p.y==q.y || j<std::min(p.y,q.y) || j>std::max(p.y,q.y))return;
                    float hit=p.x+(j-p.y)*(q.x-p.x)/(q.y-p.y);
                    lo=std::min(lo,hit);hi=std::max(hi,hit);
                };
                edge(a,b);edge(b,c);edge(c,a);
                if(hi>=lo){start=std::max(first,int(lo)-1);end=std::min(last,int(hi)+1);}
            }
            for (int i = start; i <= end; i++) {
                float u = ((i - a.x) * by - (j - a.y) * bx) * inv,
                      v = ((j - a.y) * ax - (i - a.x) * ay) * inv, r = 1 - u - v;
                if (u < 0 || v < 0 || r < 0)
                    continue;
                float d = top ? r * a.d + u * b.d + v * c.d : 1 / (r * ia + u * ib + v * ic);
                int k = j * w + i;
                if (depth[k] <= d)
                    continue;
                Color rgb = color;
                if (tile == -2) {
                    // Perspective-correct interpolation keeps terrain tint attached to the ground.
                    float f = top ? 1 : d;
                    float sx = f * (r * a.u * ia + u * b.u * ib + v * c.u * ic);
                    float sy = f * (r * a.v * ia + u * b.v * ib + v * c.v * ic);
                    rgb = tint(tint(color, patch[1], sx), tint(patch[2], patch[3], sx), sy);
                    if (data && data->detailScale>0 && d<72) {
                        int u=int(std::floor((gridX+sx*step)*data->detailScale)) & 255;
                        int v=int(std::floor(-(gridY+sy*step)*data->detailScale)) & 255;
                        float relief=float(data->atlas[data->atlas.size()-65536+v*256+u])-128.f;
                        float gain=relief*std::clamp((72.f-d)/40.f,0.f,1.f);
                        rgb = gain<0 ? tint(rgb,0,-gain*.004f) : tint(rgb,0xfff5dc,gain*.0015f);
                    }
                    if (wet) {
                        float south = depths[0] + sx * (depths[1] - depths[0]);
                        float north = depths[2] + sx * (depths[3] - depths[2]);
                        rgb = surface::water(rgb, south + sy * (north - south), gridX + sx * step,
                                             gridY + sy * step, d);
                    }
                    if ((grid || !data) && (line(gridX,sx) || line(gridY,sy)))
                        rgb = tint(rgb, 0xe5f3ff, .5f);
                } else if (tile >= 0) {
                    float p = top ? 1 : d;
                    auto uv = [&](float f, float g, float q) {
                        float tex = p * (r * f * ia + u * g * ib + v * q * ic);
                        return (tex - std::floor(tex)) * 128 - .5f;
                    };
                    const float tx = uv(a.u, b.u, c.u), ty = uv(a.v, b.v, c.v);
                    if (!std::isfinite(tx) || !std::isfinite(ty)) continue;
                    const int x0 = int(std::floor(tx)), y0 = int(std::floor(ty));
                    auto fetch = [&](int x, int y) {
                        return data->atlas[tile * 16384 + (x & 127) + 128 * (y & 127)];
                    };
                    // Keep cutout silhouettes and picking independent of filtering.
                    rgb = fetch(int(tx + .5f), int(ty + .5f));
                    if (!rgb) continue;
                    auto row = [&](int y) {
                        auto l = fetch(x0, y), r = fetch(x0 + 1, y);
                        return tint(l ? l : rgb, r ? r : rgb, tx - x0);
                    };
                    rgb = tint(row(y0), row(y0 + 1), ty - y0);
                }
                depth[k] = d;
                ids[k] = id;
                if (wire && std::min({u, v, r}) < .033f)
                    rgb = 0x89eeba;
                else {
                    if (tile != -2)
                        rgb = tint(0, rgb, light);
                    if (id >= 0 && id == selected)
                        rgb = tint(rgb, 0xffb542, .3f);
                }
                pixel(i, j) = rgb;
            }
        }
    };
    auto tri = [&](Screen a, Screen b, Screen c, Color color, int tile, float light) {
        constexpr float nearPlane = .1f;
        if (top || std::min({a.d, b.d, c.d}) >= nearPlane) {
            raster(a, b, c, color, tile, light);
            return;
        }
        if (std::max({a.d, b.d, c.d}) < nearPlane)
            return;
        // Clip the triangle in camera space before dividing by depth.
        Screen polygon[4];
        int count = 0;
        Screen last = c;
        for (auto next : {a, b, c}) {
            if ((last.d < nearPlane) != (next.d < nearPlane)) {
                float k = (nearPlane - last.d) / (next.d - last.d);
                polygon[count++] = {last.x + (next.x - last.x) * k, last.y + (next.y - last.y) * k,
                                    nearPlane, last.u + (next.u - last.u) * k,
                                    last.v + (next.v - last.v) * k};
            }
            if (next.d >= nearPlane)
                polygon[count++] = next;
            last = next;
        }
        for (int i = 2; i < count; i++)
            raster(polygon[0], polygon[i - 1], polygon[i], color, tile, light);
    };
    if (!(std::abs(x) < 1e7 && std::abs(y) < 1e7 && std::isfinite(z)))
        return;
    int cx = int(x / step) * step, cy = int(y / step) * step;
    constexpr int extent = 220;
    constexpr int stride = extent*2+1;
    // Cache terrain in world space across camera orbits. Never share mutable
    // samples between the main view and a detached camera.
    const uint64_t revision=land?land->revision:0;
    if(data && !top && (sampleCache.empty() || sampleStep!=step || cx!=sampleX || cy!=sampleY || sampleWater!=water || sampleRevision!=revision)) {
        sampleCache.assign(stride*stride,GroundSample{});
        sampleStep=step;sampleX=cx;sampleY=cy;sampleWater=water;sampleRevision=revision;
    }
    // Camera-space grid. Use the same sector addressing as the BHD preview
    // writer.
    auto terrain = [&](int i, int j, Color &shade, float &level) {
        GroundSample* sample=nullptr;
        if(data && !top) {
            sample=&sampleCache[((j-cy)/step+extent)*stride+(i-cx)/step+extent];
            if(sample->color!=0xffffffff){
                shade=sample->color;
                level=sample->level;
                return m.camera(i-x,j-y,water-std::min(level,0.f)-z);
            }
        }
        int n = data ? data->index(i, j) : -1;
        double base = n < 0 ? 0 : data->heights[n] / 256.;
        shade = n < 0 || !data->colors[n] ? 0x566050 : data->colors[n];
        if (groundMaterial)
            shade = groundMaterial(i, j, shade);
        if (land)
            if (auto c = land->at(i, j)) {
                if (c->height >= 0)
                    base = c->height / 256.;
                shade = land->pigment(i, j, shade, *c);
            }
        level = data ? float(water - base) : 0;
        if (data && level < 1) {
            float dx = float(soil(i + 1, j) - soil(i - 1, j)) * .5f;
            float dy = float(soil(i, j + 1) - soil(i, j - 1)) * .5f;
            shade = surface::terrain(shade, dx, dy);
        }
        if(sample)*sample={shade,level};
        return m.camera(i - x, j - y, std::max(base, water) - z);
    };
    // Skip off-screen strips before looking up their terrain samples. Height
    // can only decrease forward depth with the editor's downward pitch.
    int reachX = extent, reachY = extent;
    if (top) {
        reachX = int(std::min(double(extent), m.u * m.dist / (m.f * step) + 2));
        reachY = int(std::min(double(extent), m.v * m.dist / (m.f * step) + 2));
    }
    struct Sample {
        Screen point;
        Color shade;
        float level;
    };
    auto drawScene = [&] {
        id = -1;
        std::array<Sample, 2 * extent + 1> rows[2];
        std::array<int, 2 * extent + 1> seen[2] = {};
        for (int row = 0; row < reachY * 2; row++) {
            int j = cy + (row - reachY) * step;
            gridY = j;
            auto sample = [&](int r, int col, int corner) {
                auto &value = rows[r % 2][col];
                auto &tag = seen[r % 2][col];
                if (tag != r + 1) {
                    value.point =
                        terrain(cx + (col - reachX) * step, cy + (r - reachY) * step, value.shade, value.level);
                    tag = r + 1;
                }
                patch[corner] = value.shade;
                depths[corner] = value.level;
                return value.point;
            };
            for (int start = 0; start < 2 * reachX; start += 16) {
                int end = std::min(2 * reachX, start + 16);
                if (!top && m.t >= 0) {
                    auto p =
                        m.camera(cx + (start - reachX + 8) * step - x, j - y, std::max(water, 0.) - z);
                    double margin = 9 * step + .01;
                    if (p.d + margin < .1 || std::abs(p.x) > m.u * (p.d + margin) / m.f + margin)
                        continue;
                }
                auto a = sample(row, start, 0), b = sample(row + 1, start, 2);
                for (int col = start; col < end; col++) {
                    int i = cx + (col - reachX) * step;
                    auto c = sample(row, col + 1, 1), d = sample(row + 1, col + 1, 3);
                    gridX = i;
                    wet = depths[0] > 0 || depths[1] > 0 || depths[2] > 0 || depths[3] > 0;
                    a.u = b.u = a.v = c.v = 0;
                    c.u = d.u = b.v = d.v = 1;
                    tri(a, c, d, patch[0], -2, 1);
                    tri(d, b, a, patch[0], -2, 1);
                    a = c;
                    b = d;
                    patch[0] = patch[1];
                    patch[2] = patch[3];
                    depths[0] = depths[1];
                    depths[2] = depths[3];
                }
            }
        }
        if (data)
            for (size_t index = 0; index < objects.size(); index++) {
                const auto &o = objects[index];
                if (!show[o.partition])
                    continue;
                auto mesh = data->meshes.find(o.type);
                if (mesh == data->meshes.end())
                    continue;
                auto p = m.camera(o.x - x, o.y - y, o.z - z);
                if (!top && (p.d < -60 || p.d > 400))
                    continue;
                auto scale = (top ? m.dist : std::max(0., double(p.d))) / m.f;
                if (std::abs(p.x) > m.u * scale + 65 || std::abs(p.y) > m.v * scale + 65)
                    continue;
                // Cull using the mesh bounding sphere before rotating every triangle.
                const double radius = data->radius.at(o.type);
                // A distant mesh must have ground under its full footprint.
                // The camera depth limit alone admits trees outside the patch.
                if (!top && std::max(std::abs(o.x-cx),std::abs(o.y-cy)) + radius > extent*step)
                    continue;
                const double reach = top ? m.dist : p.d + radius;
                if (reach < .1 || std::abs(p.x) > m.u * reach / m.f + radius ||
                    std::abs(p.y) > m.v * reach / m.f + radius)
                    continue;
                id = int(index);
                double cs = std::cos(o.heading * rad), sn = std::sin(o.heading * rad);
                double cp=std::cos(o.pitch*rad),sp=std::sin(o.pitch*rad);
                auto transform = [&](const Vertex &a) {
                    auto forward=a.y*cp-a.z*sp;
                    return m.camera(o.x - x + cs * a.x + sn * forward, o.y - y + cs * forward - sn * a.x,
                                    o.z - z + a.z*cp+a.y*sp, a.u, a.v);
                };
                const auto &vertices = mesh->second;
                for (size_t i = 0; i < vertices.size(); i += 3) {
                    auto &v = vertices[i];
                    tri(transform(v), transform(vertices[i + 1]), transform(vertices[i + 2]),
                        Color(v.color), int(v.texture), v.light);
                }
            }
    };
    drawScene();
#if defined(OPENBHD_GPU) || defined(OPENBHD_GL)
    bool ok=true;
#ifdef OPENBHD_GPU
    if(backend==preview::Backend::Vulkan)ok=gpu.finish(out,left,upper,depth,ids);
#endif
#ifdef OPENBHD_GL
    if(backend==preview::Backend::OpenGL)ok=gl.finish(out,left,upper,depth,ids);
#endif
    if (!ok) {
        // Submission failed after building Vulkan geometry. Rebuild once
        // with the GL pass, including fresh depth and object ID buffers.
        if (backend == preview::Backend::Vulkan && preview::tryOpenGL())
            return render(out, l, t, width, height, doc, selected);
        backend = preview::Backend::Software;
        drawScene();
    }
#endif
    // The software and GPU paths now share linear camera depth and object IDs.
    if (!top && atmosphere)
        (*atmosphere)(out, *this, m.v - m.f * m.t / std::max(.001, m.l), m.f);
    if (routeLines && markers && show[2])
        drawRoutes(doc,selected,top,w,h,[&](const editor::Object &o,RoutePoint &pt){
            auto p=m.camera(o.x-x,o.y-y,o.z-z);
            if(!top&&(p.d<=.1||p.d>300))return false;
            p=project(p);
            pt={p.x,p.y};
            return true;
        },[&](int u,int v,Color c){pixel(u,v)=c;});
    auto marker = [&](int index) {
        const auto &o = objects[index];
        if (!show[o.partition])
            return;
        bool chosen = index == selected;
        if (!chosen && (!markers || (data && data->meshes.count(o.type) && !top)))
            return;
        auto p = m.camera(o.x - x, o.y - y, o.z - z);
        if (!top && (p.d <= .1 || p.d > 300))
            return;
        if (!chosen && !top && data && o.type != 6001 && p.d > std::max(62., distance + 10))
            return;
        p = project(p);
        if (!(p.x >= 0 && p.x < w && p.y >= 0 && p.y < h))
            return;
        int u = int(p.x), v = int(p.y);
        if (!chosen && !top && depth[v * w + u] + 1 < p.d)
            return;
        int radius = chosen ? 7 : o.type == 6001 ? 5 : 3;
        Color color = chosen             ? 0xffc349
                      : o.type == 6001   ? 0x7fffaf
                      : o.partition == 2 ? 0xffdf88
                                         : 0xc7e1ed;
        for (int j = std::max(0, v - radius - 1); j <= std::min(h - 1, v + radius + 1); j++) {
            for (int i = std::max(0, u - radius - 1); i <= std::min(w - 1, u + radius + 1); i++) {
                int r = std::abs(i - u) + std::abs(j - v);
                if (r <= radius + 1) {
                    ids[j * w + i] = index;
                    if (r >= radius - 1 || r <= 1)
                        pixel(i, j) = r == radius + 1 ? 0x191d21 : color;
                }
            }
        }
    };
    for (size_t k = 0; k < objects.size(); ++k)
        if (int(k) != selected)
            marker(int(k));
    if (selected >= 0 && selected < int(objects.size()))
        marker(selected);
    cachedBackend=int(preview::active());
    camera = state;
    geometry.resize(objects.size());
    std::transform(objects.begin(), objects.end(), geometry.begin(), pose);
    transfer(false);
    cached = true;
}

void View::startSecond(View &target) const {
    if (parked) {
        parked->apply(target);
        return;
    }
    Pose(*this).apply(target);
    target.top = false;
    target.yaw += 90;
}

void View::swapCameras() {
    if (!split || !dual)
        return;
    Pose main(*this);
    if (independent && other) {
        Pose(*other).apply(*this);
        main.apply(*other);
    } else {
        startSecond(*this);
        parked = main;
    }
}

void View::draw(Canvas &out, int l, int t, int width, int height, const editor::Document &doc,
                int selected) {
    // Linked views share immutable geometry but have independent depth and pick targets.
    const int extent=horizontal?height:width;
    const bool pair = split && extent >= 360 && width>0 && height>0;
    const int first = pair ? std::clamp(int((extent-3)*splitRatio),160,extent-163) : extent;
    const int dx = horizontal ? 0 : first + 3, dy = horizontal ? first + 3 : 0;
    auto pane = [&](View &v, bool second) {
        if (second)
            v.render(out, l + dx, t + dy, width - dx, height - dy, doc, selected);
        else
            v.render(out, l, t, horizontal ? width : first, horizontal ? first : height, doc, selected);
    };
    pane(*this, pair && reverse);
    // Preserve camera B without keeping a hidden pane's depth, IDs or terrain cache.
    if (independent && other && (!pair || !dual || !other.unique())) {
        parked.emplace(*other);
        independent = false;
    }
    if (other && !other.unique())
        other.reset();
    mapSize = 0;
    if (pair) {
        if (!other)
            other = std::make_shared<View>();
        auto &aux = *other;
        aux.data = data;
        aux.land = land;
        if (dual) {
            if (!independent)
                startSecond(aux);
            independent = true;
        } else {
            Pose(*this).apply(aux);
            aux.top = !top;
        }
        aux.water = water;
        aux.groundMaterial = groundMaterial;
        aux.setAtmosphere(atmosphere);
        aux.grid = grid;
        aux.spacing = spacing;
        aux.wire = wire;
        aux.markers = markers;
        aux.routeLines = routeLines;
        std::copy_n(show, 4, aux.show);
        pane(aux, !reverse);
        for(int j=std::max(0,horizontal?t+first:t);j<std::min(out.h,t+(horizontal?first+3:height));++j)
            for(int i=std::max(0,horizontal?l:l+first);i<std::min(out.w,l+(horizontal?width:first+3));++i)
                out.pixels[j * out.w + i] = 0x1b1e22;
    } else
        other.reset();
    if (minimap && w >= 116 && h >= 116)
        overview(out, doc, selected);
}

void View::zoomMap(double steps) {
    if (mapSize && std::isfinite(steps))
        mapRange = std::clamp(mapScale * mapSize * std::pow(.8, steps), 40., 4500.);
}

void View::overview(Canvas &out, const editor::Document &doc, int selected) {
    mapSize = std::clamp(miniSize, 96, std::min({360, w - 20, h - 20}));
    mapX = left + (mapCorner < 2 ? w - mapSize - 10 : 10);
    mapY = upper + (mapCorner == 1 || mapCorner == 2 ? h - mapSize - 10 : 10);
    mapScale = (mapRange > 0 ? mapRange : std::clamp(distance * 5., 140., 1500.)) / mapSize;
    int center = mapSize / 2;
    auto pixel = [&](int i, int j) -> Color & { return out.pixels[(mapY + j) * out.w + mapX + i]; };
    for (int j = 0; j < mapSize; j++)
        for (int i = 0; i < mapSize; i++) {
            if (i == 0 || j == 0 || i == mapSize - 1 || j == mapSize - 1) {
                pixel(i, j) = 0x141819;
                continue;
            }
            if (i == 1 || j == 1 || i == mapSize - 2 || j == mapSize - 2) {
                pixel(i, j) = 0xbec3bf;
                continue;
            }
            Color c = 0x354135;
            if (data && std::abs(x) < 1e7 && std::abs(y) < 1e7) {
                const int east = int(std::round(x + (i - center) * mapScale));
                const int north = int(std::round(y - (j - center) * mapScale));
                int n = data->index(east, north);
                if (n >= 0)
                    c = data->colors[n];
                if (land) {
                    auto sample = land->at(east, north);
                    if (sample)
                        c = land->pigment(east,north,c,*sample);
                }
                if (soil(east, north) < water)
                    c = 0x39667a;
            }
            pixel(i, j) = tint(0x191e20, c, (i % 25 == 0 || j % 25 == 0) ? .52f : .72f);
        }
    auto dot = [&](int i, int j, Color c) {
        if (i > 1 && j > 1 && i < mapSize - 2 && j < mapSize - 2)
            pixel(i, j) = c;
    };
    if (routeLines && markers && show[2])
        drawRoutes(doc,selected,true,mapSize,mapSize,[&](const editor::Object &o,RoutePoint &pt){
            pt={center+(o.x-x)/mapScale,center-(o.y-y)/mapScale};
            return true;
        },dot);
    auto mark = [&](int index) {
        const auto &o = doc.objects()[index];
        if (!show[o.partition] || (!markers && selected != index))
            return;
        int i = center + int(std::round((o.x - x) / mapScale));
        int j = center - int(std::round((o.y - y) / mapScale));
        if (i < 2 || j < 2 || i >= mapSize - 2 || j >= mapSize - 2)
            return;
        constexpr Color colors[] = {0x99cdf2, 0xbfb9a6, 0xe8cf92, 0xbee999};
        auto color = selected == index ? 0xffc348 : o.type == 6001 ? 0x76ffcb : colors[o.partition];
        int r = selected == index ? 3 : o.partition == 1 ? 0 : 1;
        for (int dy = -r; dy <= r; ++dy)
            for (int dx = -r; dx <= r; ++dx)
                if (std::abs(dx) + std::abs(dy) <= r)
                    dot(i + dx, j + dy, color);
    };
    for (size_t i = 0; i < doc.objects().size(); ++i)
        if (int(i) != selected)
            mark(int(i));
    // Show the eye and field of view, or the current orthographic extent.
    const double a = yaw * rad;
    double forward = top ? 0 : distance * std::cos(pitch * rad) / mapScale;
    double eyeX = center - forward * std::sin(a), eyeY = center + forward * std::cos(a);
    double halfH = distance / (mapScale * 1.62), halfW = halfH * w / h;
    if (top) {
        int dx = std::min(center - 4, int(halfW)), dy = std::min(center - 4, int(halfH));
        for (int sign : {-1, 1}) {
            for (int i = -dx; i <= dx; i++)
                dot(center + i, center + dy * sign, 0xf4efd0);
            for (int i = -dy; i <= dy; i++)
                dot(center + dx * sign, center + i, 0xf4efd0);
        }
    } else {
        for (int sign : {-1, 1}) {
            double angle = a + sign * std::atan(double(w) / (1.62 * h));
            for (int i = 0; i < center * .85; i++)
                dot(int(eyeX + std::sin(angle) * i), int(eyeY - std::cos(angle) * i), 0xe5e1cd);
        }
    }
    if (selected >= 0 && selected < int(doc.objects().size()))
        mark(selected);
    for (int sign : {-1, 1})
        for (int i = 4; i <= 7; ++i) {
            dot(center + sign * i, center, 0xffffff);
            dot(center, center + sign * i, 0xffffff);
        }
}

uint32_t View::groundColor(int i, int j, bool layered) const {
    int n = data ? data->index(i, j) : -1;
    uint32_t shade = n < 0 || !data->colors[n] ? 0x566050 : data->colors[n];
    if (groundMaterial)
        shade = groundMaterial(i, j, shade);
    if (land)
        if (auto c = land->at(i, j))
            return layered        ? land->pigment(i, j, shade, *c)
                   : c->color < 0 ? shade
                                  : uint32_t(c->color);
    return shade;
}
double View::soil(int i, int j) const {
    if (land)
        if (auto cell = land->at(i, j); cell && cell->height >= 0)
            return cell->height / 256.;
    return data ? data->height(i, j) : 0;
}

bool View::updated(bool changed) {
    if (changed) {
        sampleStep=0;
        if(other)other->sampleStep=0;
        cached = false;
        if (other)
            other->cached = false;
        water = land->sea < 0 ? defaultWater : land->sea / 256.;
    }
    return changed;
}
void View::loadLand(const std::filesystem::path &bms) {
    auto next = std::make_shared<Land>();
    next->read(std::filesystem::path(bms).replace_extension(".land"));
    land = std::move(next);
    updated(true);
}
std::vector<unsigned char> View::landBytes() const {
    return land ? land->bytes() : Land::Bytes{};
}
void View::saveLand(const std::filesystem::path &bms, SaveBatch *batch) {
    if (!land)
        land = std::make_shared<Land>();
    auto file = bms;
    file.replace_extension(".land");
    if (file == bms)
        throw std::runtime_error("Choose a .bms mission filename");
    land->write(file, batch);
}
bool View::landDirty() const { return land && land->saved != land->revision; }
bool View::brush(double east, double north, double radius, double delta) {
    if (!data)
        throw std::runtime_error("Load terrain before sculpting");
    if (!(std::abs(east) <= 32768 && std::abs(north) <= 32768 && radius >= 1 && radius <= 64 &&
          std::abs(delta) <= 256))
        throw std::runtime_error("Invalid terrain brush");
    if (!land)
        land = std::make_shared<Land>();
    Land::Stroke s;
    s.beforeWater = s.afterWater = land->sea;
    for (int j = int(std::ceil(north - radius)); j <= north + radius; j++)
        for (int i = int(std::ceil(east - radius)); i <= east + radius; i++) {
            if (!Land::inside(i, j))
                continue;
            double t = std::hypot(i - east, j - north) / radius;
            if (t >= 1)
                continue;
            double base = soil(i, j) * 256;
            int value = int(std::clamp(
                std::round(base + 256 * delta * (1 - t) * (1 - t) * (1 + 2 * t)), 0., 65535.));
            if (value == base)
                continue;
            auto old = land->at(i, j);
            Land::Cell before = old ? *old : Land::Cell{}, after = before;
            after.height = value;
            s.changes.push_back({Land::key(i, j), before, after, bool(old)});
        }
    return updated(land->apply(std::move(s)));
}
bool View::setWater(double meters) {
    if (!(meters >= 0 && meters <= 65535. / 256))
        throw std::runtime_error("Water level outside valid range");
    if (!land)
        land = std::make_shared<Land>();
    Land::Stroke s;
    s.beforeWater = land->sea;
    s.afterWater = int(std::round(meters * 256));
    return updated(land->apply(std::move(s)));
}
bool View::undoLand() {
    if (!land || !land->cursor)
        return false;
    land->replay(land->history[--land->cursor], false);
    return updated(true);
}
bool View::redoLand() {
    if (!land || land->cursor == land->history.size())
        return false;
    land->replay(land->history[land->cursor++], true);
    return updated(true);
}

#include "model_mesh.inl"

bool View::project(double east,double north,double height,int &px,int &py) const {
    if(w<=0||h<=0)return false;
    Lens lens(*this,w,h);
    auto p=lens.camera(east-x,north-y,height-z);
    if(!top&&p.d<=.1)return false;
    double scale=lens.f/(top?lens.dist:p.d);
    double u=lens.u+p.x*scale,v=lens.v-p.y*scale;
    if(!(u>=0&&u<w&&v>=0&&v<h))return false;
    px=left+int(u);
    py=upper+int(v);
    return !inMap(px,py);
}

#include "navigation_mesh.inl"
