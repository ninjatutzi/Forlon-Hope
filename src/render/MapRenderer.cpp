// Map rendering: a procedural terrain texture, a province-id texture and a small lookup texture
// are combined in a fragment shader that draws map-mode colours, borders, occupation stripes and highlights.
#include "render/MapRenderer.h"
#include "ui/Settings.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <queue>
#include <random>

#include "raymath.h"
#include "rlgl.h"

namespace fh {

static const char* kMapFS = R"(#version 330
in vec2 fragTexCoord;
in vec4 fragColor;
uniform sampler2D texture0;      // province ids
uniform sampler2D terrainTex;
uniform sampler2D lutTex;
uniform vec2 mapSize;
uniform float zoom;
uniform float time;
uniform float fillAlpha;
uniform int selected;
uniform int hovered;
out vec4 finalColor;

int idAt(vec2 uv) {
    vec4 c = texture(texture0, uv);
    return int(c.r * 255.0 + 0.5) + int(c.g * 255.0 + 0.5) * 256;
}
float kindAt(vec2 uv) { return texture(texture0, uv).b * 255.0; }
vec4 lut(int id, int row) {
    if (id >= 1024) return vec4(0.0);
    return texelFetch(lutTex, ivec2(id, row), 0);
}
int ownerOf(int id) {
    vec4 o = lut(id, 1);
    return int(o.r * 255.0 + 0.5) + int(o.g * 255.0 + 0.5) * 256;
}

float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float vnoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1.0, 0.0)), f.x), mix(hash(i + vec2(0.0, 1.0)), hash(i + vec2(1.0, 1.0)), f.x), f.y);
}

void main() {
    vec2 uv = fragTexCoord;
    vec2 texel = 1.0 / mapSize;
    int id = idAt(uv);
    float kind = kindAt(uv);
    vec3 base = texture(terrainTex, uv).rgb;
    vec3 col = base;
    bool land = kind < 0.5;

    if (land) {
        // seasons: snow cover and mud are painted onto the ground first, so the nation colours stay readable
        vec4 season = lut(id, 3);
        float cover = 0.0;
        if (season.a > 0.01 || season.g > 0.01) {
            vec2 p = uv * mapSize;
            float n = vnoise(p * 0.09) * 0.65 + vnoise(p * 0.31) * 0.35;
            cover = smoothstep(0.0, 0.35, season.a * 1.4 - (1.0 - n) * 0.55);
            base = mix(base, vec3(0.93, 0.95, 0.98) * (0.88 + 0.12 * n), cover * 0.9);
            base = mix(base, vec3(0.40, 0.33, 0.24), season.g * 0.35);
        }
        vec4 fill = lut(id, 0);
        col = mix(base, fill.rgb * (0.75 + 0.35 * dot(base, vec3(0.33))), fill.a * fillAlpha * (1.0 - 0.25 * cover));
        col = mix(col, vec3(0.95, 0.96, 0.99), cover * 0.18);
        // occupation stripes
        vec4 stripe = lut(id, 2);
        if (stripe.a > 0.5) {
            vec2 p = uv * mapSize;
            float s = mod(p.x + p.y, 9.0);
            if (s < 3.5) col = mix(col, stripe.rgb, 0.75);
        }
        if (id == hovered) col = mix(col, vec3(1.0), 0.18);
    }

    // borders
    float w = max(0.55, 1.25 / zoom);
    int myOwner = land ? ownerOf(id) : -1;
    float provBorder = 0.0, countryBorder = 0.0, selBorder = 0.0, seaBorder = 0.0;
    for (int i = 0; i < 4; ++i) {
        vec2 off = (i == 0) ? vec2(w, 0.0) : (i == 1) ? vec2(-w, 0.0) : (i == 2) ? vec2(0.0, w) : vec2(0.0, -w);
        vec2 nuv = uv + off * texel;
        int nid = idAt(nuv);
        if (nid == id) continue;
        float nkind = kindAt(nuv);
        if (land && nkind < 0.5) {
            if (ownerOf(nid) != myOwner) countryBorder = 1.0; else provBorder = 1.0;
        } else if (!land && nkind > 0.5 && nkind < 1.5) {
            seaBorder = 1.0;
        }
        if (id == selected || nid == selected) selBorder = 1.0;
    }
    if (land) {
        float provAlpha = clamp((zoom - 0.6) * 0.5, 0.12, 0.45);
        col = mix(col, col * 0.35, provBorder * provAlpha);
        col = mix(col, vec3(0.08, 0.06, 0.05), countryBorder * 0.85);
    } else if (kind < 1.5) {
        col = mix(col, col * 0.75, seaBorder * clamp((zoom - 1.5) * 0.3, 0.0, 0.35));
    }
    if (selBorder > 0.0) {
        float pulse = 0.65 + 0.35 * sin(time * 5.0);
        col = mix(col, vec3(1.0, 0.92, 0.55), pulse);
    }
    finalColor = vec4(col, 1.0);
}
)";

const char* MapModeName(MapMode m) {
    switch (m) {
        case MapMode::Political: return "Political";
        case MapMode::Terrain: return "Terrain";
        case MapMode::Culture: return "Culture";
        case MapMode::Religion: return "Religion";
        case MapMode::Population: return "Population";
        case MapMode::Diplomacy: return "Diplomacy";
        case MapMode::Resources: return "Resources";
        case MapMode::Supply: return "Supply";
        default: return "?";
    }
}

Color ToColor(Color3 c, unsigned char a) { return Color{c.r, c.g, c.b, a}; }

void DrawFlagRL(Rectangle r, const FlagSpec& f) {
    auto C = [&](int i) { return f.colors.empty() ? WHITE : ToColor(f.colors[std::min<int>(i, (int)f.colors.size() - 1)]); };
    const std::string& t = f.type;
    if (t == "v3") {
        float w = r.width / 3;
        for (int i = 0; i < 3; ++i) DrawRectangleRec({r.x + w * i, r.y, w + 0.5f, r.height}, C(i));
    } else if (t == "v2") {
        DrawRectangleRec({r.x, r.y, r.width / 2, r.height}, C(0));
        DrawRectangleRec({r.x + r.width / 2, r.y, r.width / 2, r.height}, C(1));
    } else if (t == "h3") {
        float h = r.height / 3;
        for (int i = 0; i < 3; ++i) DrawRectangleRec({r.x, r.y + h * i, r.width, h + 0.5f}, C(i));
    } else if (t == "h2") {
        DrawRectangleRec({r.x, r.y, r.width, r.height / 2}, C(0));
        DrawRectangleRec({r.x, r.y + r.height / 2, r.width, r.height / 2}, C(1));
    } else if (t == "nordic") {
        DrawRectangleRec(r, C(0));
        DrawRectangleRec({r.x + r.width * 0.3f, r.y, r.width * 0.14f, r.height}, C(1));
        DrawRectangleRec({r.x, r.y + r.height * 0.42f, r.width, r.height * 0.16f}, C(1));
    } else if (t == "cross") {
        DrawRectangleRec(r, C(0));
        DrawRectangleRec({r.x + r.width * 0.43f, r.y, r.width * 0.14f, r.height}, C(1));
        DrawRectangleRec({r.x, r.y + r.height * 0.4f, r.width, r.height * 0.2f}, C(1));
    } else if (t == "swiss") {
        DrawRectangleRec(r, C(0));
        DrawRectangleRec({r.x + r.width * 0.42f, r.y + r.height * 0.2f, r.width * 0.16f, r.height * 0.6f}, C(1));
        DrawRectangleRec({r.x + r.width * 0.28f, r.y + r.height * 0.4f, r.width * 0.44f, r.height * 0.2f}, C(1));
    } else if (t == "union") {
        DrawRectangleRec(r, C(0));
        DrawLineEx({r.x, r.y}, {r.x + r.width, r.y + r.height}, r.height * 0.2f, C(1));
        DrawLineEx({r.x, r.y + r.height}, {r.x + r.width, r.y}, r.height * 0.2f, C(1));
        DrawLineEx({r.x, r.y}, {r.x + r.width, r.y + r.height}, r.height * 0.07f, C(2));
        DrawLineEx({r.x, r.y + r.height}, {r.x + r.width, r.y}, r.height * 0.07f, C(2));
        DrawRectangleRec({r.x + r.width * 0.4f, r.y, r.width * 0.2f, r.height}, C(1));
        DrawRectangleRec({r.x, r.y + r.height * 0.35f, r.width, r.height * 0.3f}, C(1));
        DrawRectangleRec({r.x + r.width * 0.45f, r.y, r.width * 0.1f, r.height}, C(2));
        DrawRectangleRec({r.x, r.y + r.height * 0.42f, r.width, r.height * 0.16f}, C(2));
    } else if (t == "crescent") {
        DrawRectangleRec(r, C(0));
        Vector2 c{r.x + r.width * 0.45f, r.y + r.height * 0.5f};
        DrawCircleV(c, r.height * 0.3f, C(1));
        DrawCircleV({c.x + r.height * 0.09f, c.y}, r.height * 0.25f, C(0));
    } else if (t == "lozenge") {
        int n = 6;
        float w = r.width / n, h = r.height / 4;
        for (int y = 0; y < 4; ++y)
            for (int x = 0; x < n; ++x) DrawRectangleRec({r.x + x * w, r.y + y * h, w + 0.5f, h + 0.5f}, ((x + y) % 2) ? C(1) : C(0));
    } else {
        DrawRectangleRec(r, C(0));
        if (f.colors.size() > 1) DrawCircleV({r.x + r.width / 2, r.y + r.height / 2}, r.height * 0.25f, C(1));
    }
    DrawRectangleLinesEx(r, 1, Color{20, 15, 10, 200});
}

// ---------------------------------------------------------------------------
// procedural noise
static inline uint32_t Hash(int x, int y, int s) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
static inline float ValueNoise(float x, float y, int s) {
    int xi = (int)std::floor(x), yi = (int)std::floor(y);
    float fx = x - xi, fy = y - yi;
    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    auto v = [&](int a, int b) { return (Hash(a, b, s) & 0xFFFF) / 65535.f; };
    float a = v(xi, yi), b = v(xi + 1, yi), c = v(xi, yi + 1), d = v(xi + 1, yi + 1);
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}
static float Fbm(float x, float y, int s, int oct = 4) {
    float sum = 0, amp = 0.5f, f = 1;
    for (int i = 0; i < oct; ++i) { sum += amp * ValueNoise(x * f, y * f, s + i * 17); amp *= 0.5f; f *= 2.03f; }
    return sum;
}
static void BoxBlur(std::vector<float>& d, int W, int H, int r) {
    std::vector<float> tmp(d.size());
    for (int y = 0; y < H; ++y) {
        float acc = 0;
        int cnt = 0;
        for (int x = -r; x <= r; ++x) if (x >= 0 && x < W) { acc += d[(size_t)y * W + x]; ++cnt; }
        for (int x = 0; x < W; ++x) {
            tmp[(size_t)y * W + x] = acc / cnt;
            int xo = x - r, xi = x + r + 1;
            if (xo >= 0) { acc -= d[(size_t)y * W + xo]; --cnt; }
            if (xi < W) { acc += d[(size_t)y * W + xi]; ++cnt; }
        }
    }
    for (int x = 0; x < W; ++x) {
        float acc = 0;
        int cnt = 0;
        for (int y = -r; y <= r; ++y) if (y >= 0 && y < H) { acc += tmp[(size_t)y * W + x]; ++cnt; }
        for (int y = 0; y < H; ++y) {
            d[(size_t)y * W + x] = acc / cnt;
            int yo = y - r, yi = y + r + 1;
            if (yo >= 0) { acc -= tmp[(size_t)yo * W + x]; --cnt; }
            if (yi < H) { acc += tmp[(size_t)yi * W + x]; ++cnt; }
        }
    }
}

void MapRenderer::BuildTerrainTexture(World& w) {
    const int W = w.map.width, H = w.map.height;
    const size_t N = (size_t)W * H;
    static const float baseH[(int)Terrain::Count] = {0.12f, 0.25f, 0.45f, 0.85f, 0.04f, 0.10f};
    static const Color3 tcol[(int)Terrain::Count] = {
        {158, 160, 98}, {78, 108, 62}, {150, 138, 92}, {136, 122, 104}, {104, 122, 92}, {192, 176, 118}};
    std::vector<float> hgt(N), cr(N), cg(N), cb(N);
    for (size_t i = 0; i < N; ++i) {
        int id = w.map.ids[i];
        if (w.map.kind[i] == 0 && id < (int)w.provinces.size()) {
            Terrain t = w.provinces[id].terrain;
            hgt[i] = baseH[(int)t];
            cr[i] = tcol[(int)t].r; cg[i] = tcol[(int)t].g; cb[i] = tcol[(int)t].b;
        } else if (w.map.kind[i] == 2) {
            hgt[i] = 0.3f; cr[i] = 128; cg[i] = 118; cb[i] = 100;
        } else {
            hgt[i] = 0.0f; cr[i] = 158; cg[i] = 160; cb[i] = 98;
        }
    }
    BoxBlur(hgt, W, H, 9);
    BoxBlur(cr, W, H, 5); BoxBlur(cg, W, H, 5); BoxBlur(cb, W, H, 5);

    // distance to the coast for sea pixels
    std::vector<uint8_t> dist(N, 255);
    std::queue<int> q;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            size_t i = (size_t)y * W + x;
            if (w.map.kind[i] != 1) { dist[i] = 0; q.push((int)i); }
        }
    while (!q.empty()) {
        int i = q.front(); q.pop();
        int x = i % W, y = i / W;
        if (dist[i] >= 60) continue;
        const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
        for (int k = 0; k < 4; ++k) {
            int nx = x + dx[k], ny = y + dy[k];
            if (nx < 0 || ny < 0 || nx >= W || ny >= H) continue;
            size_t ni = (size_t)ny * W + nx;
            if (dist[ni] > dist[i] + 1) { dist[ni] = dist[i] + 1; q.push((int)ni); }
        }
    }

    Image img = GenImageColor(W, H, BLACK);
    Color* px = (Color*)img.data;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            size_t i = (size_t)y * W + x;
            uint8_t kind = w.map.kind[i];
            float n1 = Fbm(x * 0.02f, y * 0.02f, 11), n2 = Fbm(x * 0.09f, y * 0.09f, 23, 3);
            if (kind == 1) {
                float d = std::min(1.f, dist[i] / 55.f);
                float shallow = 1.f - d;
                Vector3 deep{30, 58, 92}, sh{82, 126, 150};
                float wave = (n2 - 0.5f) * 10.f;
                Vector3 c = Vector3Lerp(deep, sh, shallow * shallow);
                if (dist[i] <= 2) c = Vector3Lerp(c, Vector3{150, 175, 170}, 0.45f);
                px[i] = Color{(unsigned char)std::clamp(c.x + wave, 0.f, 255.f), (unsigned char)std::clamp(c.y + wave, 0.f, 255.f),
                              (unsigned char)std::clamp(c.z + wave * 1.3f, 0.f, 255.f), 255};
                continue;
            }
            float h = hgt[i] + (n1 - 0.5f) * 0.25f + (n2 - 0.5f) * 0.08f * (0.3f + hgt[i]);
            float hx = (x > 0 ? hgt[i - 1] : hgt[i]) - (x + 1 < W ? hgt[i + 1] : hgt[i]);
            float hy = (y > 0 ? hgt[i - W] : hgt[i]) - (y + 1 < H ? hgt[i + W] : hgt[i]);
            float shade = 1.0f + (hx + hy) * 9.0f + (n2 - 0.5f) * 0.12f;
            float r = cr[i], g = cg[i], b = cb[i];
            // latitude: cool north, arid south
            float lat = (float)y / H;
            if (lat < 0.25f) { float k = (0.25f - lat) * 1.2f; r -= 18 * k; b += 10 * k; }
            if (lat > 0.82f) { float k = (lat - 0.82f) * 3.f; r += 25 * k; g += 10 * k; b -= 10 * k; }
            // forest speckle & mountain snow
            int id = w.map.ids[i];
            if (kind == 0 && id < (int)w.provinces.size()) {
                Terrain t = w.provinces[id].terrain;
                if (t == Terrain::Forest && n2 > 0.55f) { r *= 0.82f; g *= 0.88f; b *= 0.8f; }
                if (t == Terrain::Mountains && h > 0.85f) { float s = std::min(1.f, (h - 0.85f) * 6.f); r += (235 - r) * s; g += (235 - g) * s; b += (240 - b) * s; }
                if (t == Terrain::Marsh && n2 > 0.6f) { r *= 0.85f; g *= 0.95f; b *= 1.05f; }
            }
            r *= shade; g *= shade; b *= shade;
            // coastline
            bool coast = false;
            if (x > 0 && w.map.kind[i - 1] == 1) coast = true;
            if (x + 1 < W && w.map.kind[i + 1] == 1) coast = true;
            if (y > 0 && w.map.kind[i - W] == 1) coast = true;
            if (y + 1 < H && w.map.kind[i + W] == 1) coast = true;
            if (coast) { r *= 0.55f; g *= 0.55f; b *= 0.55f; }
            px[i] = Color{(unsigned char)std::clamp(r, 0.f, 255.f), (unsigned char)std::clamp(g, 0.f, 255.f), (unsigned char)std::clamp(b, 0.f, 255.f), 255};
        }
    terrainTex_ = LoadTextureFromImage(img);
    GenTextureMipmaps(&terrainTex_);
    SetTextureFilter(terrainTex_, TEXTURE_FILTER_TRILINEAR);
    UnloadImage(img);
}

bool MapRenderer::Init(World& w) {
    const int W = w.map.width, H = w.map.height;
    Image idImg = GenImageColor(W, H, BLACK);
    Color* px = (Color*)idImg.data;
    for (size_t i = 0; i < w.map.ids.size(); ++i)
        px[i] = Color{(unsigned char)(w.map.ids[i] & 0xFF), (unsigned char)(w.map.ids[i] >> 8), w.map.kind[i], 255};
    idTex_ = LoadTextureFromImage(idImg);
    SetTextureFilter(idTex_, TEXTURE_FILTER_POINT);
    SetTextureWrap(idTex_, TEXTURE_WRAP_CLAMP);
    UnloadImage(idImg);

    BuildTerrainTexture(w);
    BuildAtlas();
    BuildGlyphs(w);
    BuildCities(w);
    provSnow_.assign(w.provinces.size(), 0.f);

    lut_.assign((size_t)lutW_ * 4 * 4, 0);
    Image lutImg = GenImageColor(lutW_, 4, BLANK);
    lutTex_ = LoadTextureFromImage(lutImg);
    SetTextureFilter(lutTex_, TEXTURE_FILTER_POINT);
    UnloadImage(lutImg);

    shader_ = LoadShaderFromMemory(nullptr, kMapFS);
    locTerrain_ = GetShaderLocation(shader_, "terrainTex");
    locLut_ = GetShaderLocation(shader_, "lutTex");
    locMapSize_ = GetShaderLocation(shader_, "mapSize");
    locZoom_ = GetShaderLocation(shader_, "zoom");
    locTime_ = GetShaderLocation(shader_, "time");
    locFill_ = GetShaderLocation(shader_, "fillAlpha");
    locSel_ = GetShaderLocation(shader_, "selected");
    locHover_ = GetShaderLocation(shader_, "hovered");

    // fonts with Latin-1 + Latin Extended-A
    std::vector<int> cps;
    for (int c = 32; c < 127; ++c) cps.push_back(c);
    for (int c = 0xA0; c <= 0x17F; ++c) cps.push_back(c);
    std::string fdir = w.dataDir + "/assets/fonts/";
    labelFont_ = LoadFontEx((fdir + "Cinzel.ttf").c_str(), 96, cps.data(), (int)cps.size());
    GenTextureMipmaps(&labelFont_.texture);
    SetTextureFilter(labelFont_.texture, TEXTURE_FILTER_TRILINEAR);
    textFont_ = LoadFontEx((fdir + "EBGaramond.ttf").c_str(), 40, cps.data(), (int)cps.size());
    SetTextureFilter(textFont_.texture, TEXTURE_FILTER_BILINEAR);
    return shader_.id > 0;
}

void MapRenderer::Shutdown() {
    UnloadTexture(idTex_);
    UnloadTexture(terrainTex_);
    UnloadTexture(lutTex_);
    UnloadTexture(atlas_);
    UnloadShader(shader_);
    UnloadFont(labelFont_);
    UnloadFont(textFont_);
}

ProvinceId MapRenderer::ProvinceAt(const World& w, Vector2 p) const {
    int id = w.map.At((int)p.x, (int)p.y);
    if (id >= (int)w.provinces.size()) return kNone;
    return id;
}

// ---------------------------------------------------------------------------
// biome decorations: trees, mountains, hills, reeds, palms and dunes drawn from a procedural atlas
static void ImgTri(Image* img, Vector2 a, Vector2 b, Vector2 c, Color col) { ImageDrawTriangle(img, a, b, c, col); }

void MapRenderer::BuildAtlas() {
    const int S = kAtlasCell * 2;  // draw at double resolution, then downsample
    Image img = GenImageColor(S * GGlyphCount, S, BLANK);
    auto ox = [&](int cell) { return (float)(cell * S); };
    auto C = [](int r, int g, int b, int a = 255) { return Color{(unsigned char)r, (unsigned char)g, (unsigned char)b, (unsigned char)a}; };
    // deciduous trees
    for (int v = 0; v < 2; ++v) {
        float x = ox(GTreeLeaf1 + v), cx = x + S / 2.f;
        ImageDrawRectangle(&img, (int)(cx - 5), (int)(S * 0.62f), 10, (int)(S * 0.3f), C(80, 55, 35));
        Color dark = v == 0 ? C(46, 82, 40) : C(60, 92, 38), mid = v == 0 ? C(64, 110, 52) : C(84, 120, 48), lite = v == 0 ? C(96, 145, 70) : C(120, 150, 62);
        ImageDrawCircleV(&img, {cx, S * 0.42f}, S * 0.30f, dark);
        ImageDrawCircleV(&img, {cx - S * 0.12f, S * 0.40f}, S * 0.20f, mid);
        ImageDrawCircleV(&img, {cx + S * 0.10f, S * 0.32f}, S * 0.19f, mid);
        ImageDrawCircleV(&img, {cx - S * 0.06f, S * 0.27f}, S * 0.12f, lite);
    }
    // conifers
    for (int v = 0; v < 2; ++v) {
        int cell = v == 0 ? GTreeConifer : GConifer2;
        float x = ox(cell), cx = x + S / 2.f;
        ImageDrawRectangle(&img, (int)(cx - 4), (int)(S * 0.75f), 8, (int)(S * 0.2f), C(70, 50, 32));
        Color d = v == 0 ? C(30, 64, 44) : C(38, 72, 50), l = v == 0 ? C(46, 90, 60) : C(56, 98, 66);
        for (int k = 0; k < 3; ++k) {
            float top = S * (0.08f + k * 0.2f), bot = S * (0.42f + k * 0.18f), hw = S * (0.16f + k * 0.07f);
            ImgTri(&img, {cx, top}, {cx - hw, bot}, {cx + hw, bot}, d);
            ImgTri(&img, {cx, top}, {cx - hw, bot}, {cx, bot}, l);
        }
    }
    // mountains
    for (int v = 0; v < 2; ++v) {
        float x = ox(GMountain1 + v);
        float peak = x + S * (v == 0 ? 0.5f : 0.42f), top = S * (v == 0 ? 0.12f : 0.2f);
        Vector2 a{peak, top}, l{x + 4, S * 0.92f}, r{x + S - 4, S * 0.92f};
        ImgTri(&img, a, l, r, C(122, 108, 92));
        ImgTri(&img, a, l, {peak + S * 0.04f, S * 0.92f}, C(150, 136, 116));  // lit face
        // snow cap
        float capY = top + S * 0.22f;
        float t = (capY - top) / (S * 0.92f - top);
        Vector2 cl{peak + (l.x - peak) * t, capY}, cr{peak + (r.x - peak) * t, capY};
        ImgTri(&img, a, cl, cr, C(236, 238, 242));
        ImgTri(&img, cl, {peak - S * 0.02f, capY + S * 0.06f}, {peak, capY}, C(236, 238, 242));
        ImgTri(&img, {peak, capY}, {peak + S * 0.05f, capY + S * 0.05f}, cr, C(210, 214, 222));
        if (v == 1) {  // a second, smaller peak
            Vector2 a2{x + S * 0.72f, S * 0.38f};
            ImgTri(&img, a2, {x + S * 0.45f, S * 0.92f}, {x + S - 2, S * 0.92f}, C(112, 100, 86));
            ImgTri(&img, a2, {x + S * 0.45f, S * 0.92f}, {x + S * 0.74f, S * 0.92f}, C(140, 126, 108));
        }
    }
    // hill: a soft bump with a lit side
    {
        float x = ox(GHill);
        for (int i = 0; i < 24; ++i) {
            float t = i / 23.f;
            float h = std::sin(t * PI) * S * 0.38f;
            Color c = t < 0.45f ? C(150, 140, 92) : C(118, 112, 72);
            ImageDrawRectangle(&img, (int)(x + 6 + t * (S - 12)), (int)(S * 0.86f - h), (int)(S / 22) + 1, (int)h, c);
        }
        ImageDrawLineEx(&img, {x + 6, S * 0.86f}, {x + S - 6, S * 0.86f}, 3, C(95, 90, 60, 200));
    }
    // reeds
    {
        float x = ox(GReeds);
        for (int i = 0; i < 9; ++i) {
            float bx = x + S * 0.2f + i * S * 0.07f;
            float h = S * (0.35f + 0.25f * ((i * 37) % 7) / 7.f);
            ImageDrawLineEx(&img, {bx, S * 0.85f}, {bx + (i % 3 - 1) * 4.f, S * 0.85f - h}, 3, C(90, 110, 70));
        }
        ImageDrawRectangle(&img, (int)(x + S * 0.15f), (int)(S * 0.85f), (int)(S * 0.7f), 4, C(70, 100, 110, 200));
    }
    // palm
    {
        float x = ox(GPalm), cx = x + S * 0.5f;
        ImageDrawLineEx(&img, {cx, S * 0.92f}, {cx + 6, S * 0.3f}, 7, C(120, 90, 55));
        for (int k = 0; k < 6; ++k) {
            float an = -PI * 0.95f + k * PI * 0.38f;
            ImageDrawLineEx(&img, {cx + 6, S * 0.3f}, {cx + 6 + std::cos(an) * S * 0.3f, S * 0.3f + std::sin(an) * S * 0.18f + S * 0.08f}, 6, C(70, 120, 50));
        }
    }
    // dune
    {
        float x = ox(GDune);
        for (int i = 0; i < 30; ++i) {
            float t = i / 29.f;
            float h = std::pow(std::sin(t * PI), 0.8f) * S * 0.22f * (t < 0.6f ? 1.f : 0.8f);
            Color c = t < 0.6f ? C(222, 196, 140) : C(196, 168, 112);
            ImageDrawRectangle(&img, (int)(x + 4 + t * (S - 8)), (int)(S * 0.8f - h), (int)(S / 28) + 1, (int)h, c);
        }
    }
    ImageResize(&img, kAtlasCell * GGlyphCount, kAtlasCell);
    atlas_ = LoadTextureFromImage(img);
    GenTextureMipmaps(&atlas_);
    SetTextureFilter(atlas_, TEXTURE_FILTER_TRILINEAR);
    UnloadImage(img);
}

void MapRenderer::BuildGlyphs(World& w) {
    glyphs_.clear();
    const int step = 6;
    std::mt19937 rng(77);
    std::uniform_real_distribution<float> U(0.f, 1.f);
    for (int gy = step / 2; gy < w.map.height; gy += step)
        for (int gx = step / 2; gx < w.map.width; gx += step) {
            float x = gx + (U(rng) - 0.5f) * step * 0.9f, y = gy + (U(rng) - 0.5f) * step * 0.9f;
            int xi = (int)x, yi = (int)y;
            if (xi < 0 || yi < 0 || xi >= w.map.width || yi >= w.map.height) continue;
            size_t i = (size_t)yi * w.map.width + xi;
            uint8_t kind = w.map.kind[i];
            if (kind == 1) continue;
            float lat = (float)(w.map.lat0 - y / w.map.pxPerLat);
            float n = Fbm(x * 0.025f, y * 0.025f, 5, 3);
            float r = U(rng);
            Glyph g{x, y, 4.f, 0, (uint8_t)(200 + U(rng) * 55), -1};
            if (kind == 2) {  // wasteland: deserts in the south, bare mountains elsewhere
                if (lat < 37.f) { if (r < 0.25f) { g.type = GDune; g.size = 9.f; } else continue; }
                else if (r < 0.5f) { g.type = r < 0.25f ? GMountain1 : GMountain2; g.size = 9.f; }
                else continue;
                glyphs_.push_back(g);
                continue;
            }
            int id = w.map.ids[i];
            if (id >= (int)w.provinces.size()) continue;
            const Province& p = w.provinces[id];
            if (std::hypot(x - p.cityX, y - p.cityY) < 5.f) continue;  // leave room for the town
            g.province = (int16_t)id;
            bool north = lat > 54.f;
            switch (p.terrain) {
                case Terrain::Forest:
                    if (r > 0.25f + (0.5f - n) * 0.5f) continue;
                    g.type = (north || r < 0.15f) ? (r < 0.1f ? GConifer2 : GTreeConifer) : (r < 0.4f ? GTreeLeaf1 : GTreeLeaf2);
                    g.size = 4.2f + U(rng) * 1.4f;
                    break;
                case Terrain::Mountains:
                    if (r < 0.55f) { g.type = r < 0.3f ? GMountain1 : GMountain2; g.size = 8.f + U(rng) * 4.f; }
                    else if (r < 0.75f) { g.type = GTreeConifer; g.size = 3.8f; }
                    else continue;
                    break;
                case Terrain::Hills:
                    if (r < 0.32f) { g.type = GHill; g.size = 6.5f + U(rng) * 2.f; }
                    else if (r < 0.45f) { g.type = lat < 42 ? GTreeLeaf2 : GTreeLeaf1; g.size = 3.8f; }
                    else continue;
                    break;
                case Terrain::Marsh:
                    if (r < 0.3f) { g.type = GReeds; g.size = 4.f; }
                    else if (r < 0.38f) { g.type = GTreeLeaf1; g.size = 3.6f; }
                    else continue;
                    break;
                case Terrain::Steppe:
                    if (lat < 34.f && r < 0.06f) { g.type = GPalm; g.size = 4.5f; }
                    else if (r < 0.03f) { g.type = GTreeLeaf2; g.size = 3.4f; }
                    else continue;
                    break;
                default:  // plains: scattered groves
                    if (n > 0.55f && r < 0.22f) { g.type = north ? GTreeConifer : GTreeLeaf1; g.size = 3.6f + U(rng); }
                    else if (lat < 33.f && r < 0.05f) { g.type = GPalm; g.size = 4.2f; }
                    else continue;
                    break;
            }
            glyphs_.push_back(g);
        }
    std::sort(glyphs_.begin(), glyphs_.end(), [](const Glyph& a, const Glyph& b) { return a.y < b.y; });
}

void MapRenderer::DrawGlyphs(World& w, const Camera2D& cam) {
    if (cam.zoom < 1.5f) return;
    float a = std::clamp((cam.zoom - 1.5f) / 0.9f, 0.f, 1.f);
    Vector2 tl = GetScreenToWorld2D({0, 0}, cam), br = GetScreenToWorld2D({(float)GetScreenWidth(), (float)GetScreenHeight()}, cam);
    auto lo = std::lower_bound(glyphs_.begin(), glyphs_.end(), tl.y - 12.f, [](const Glyph& g, float y) { return g.y < y; });
    const float cs = (float)kAtlasCell;
    for (auto it = lo; it != glyphs_.end() && it->y < br.y + 12.f; ++it) {
        const Glyph& g = *it;
        if (g.x < tl.x - 12.f || g.x > br.x + 12.f) continue;
        float snow = g.province >= 0 && (size_t)g.province < provSnow_.size() ? provSnow_[g.province] : 0.f;
        float b = g.shade / 255.f;
        Color tint{(unsigned char)(255 * b), (unsigned char)(255 * b), (unsigned char)(255 * b), (unsigned char)(255 * a)};
        if (snow > 0.05f && g.type != GDune && g.type != GPalm) {
            float k = snow * 0.55f;
            tint.r = (unsigned char)(tint.r + (235 - tint.r) * k);
            tint.g = (unsigned char)(tint.g + (240 - tint.g) * k);
            tint.b = (unsigned char)(tint.b + (250 - tint.b) * k);
        }
        Rectangle src{g.type * cs, 0, cs, cs};
        Rectangle dst{g.x - g.size / 2, g.y - g.size * 0.85f, g.size, g.size};
        DrawTexturePro(atlas_, src, dst, {0, 0}, 0, tint);
    }
}

// ---------------------------------------------------------------------------
// towns: grey houses with coloured roofs; bigger population, bigger town
void MapRenderer::BuildCities(World& w) {
    towns_.assign(w.provinces.size(), {});
    static const Color roofs[] = {{168, 64, 48, 255}, {150, 72, 52, 255}, {120, 82, 60, 255}, {92, 96, 112, 255},
                                  {186, 112, 64, 255}, {140, 50, 44, 255}, {110, 110, 120, 255}, {170, 90, 70, 255}};
    for (auto& p : w.provinces) {
        if (p.sea) continue;
        std::mt19937 rng(p.id * 7919 + 13);
        std::uniform_real_distribution<float> U(0.f, 1.f);
        int n = std::clamp((int)(p.population / 11000.0), 4, 90);
        bool capital = false;
        for (auto& c : w.countries) if (c.capital == p.id) capital = true;
        if (capital) n = (int)(n * 1.35f);
        auto& T = towns_[p.id];
        const float golden = 2.39996f;
        float southern = std::clamp((44.f - w.ProvinceLat(p)) / 6.f, 0.f, 1.f);  // flat whitewashed roofs in the south
        for (int i = 0; i < n; ++i) {
            float rad = 0.62f * std::sqrt((float)i + 0.5f) + U(rng) * 0.35f;
            float an = i * golden + U(rng) * 0.3f;
            float x = p.cityX + std::cos(an) * rad, y = p.cityY + std::sin(an) * rad * 0.8f;
            int at = w.map.At((int)x, (int)y);
            if (at != p.id) continue;
            House h;
            h.x = x; h.y = y;
            h.w = 0.55f + U(rng) * 0.45f;
            h.h = 0.45f + U(rng) * 0.35f;
            Color rc = roofs[(int)(U(rng) * 8) % 8];
            if (U(rng) < southern * 0.7f) rc = Color{(unsigned char)(200 + U(rng) * 30), (unsigned char)(170 + U(rng) * 30), (unsigned char)(130 + U(rng) * 20), 255};
            h.roof = rc;
            h.kind = 0;
            T.push_back(h);
        }
        // a church (cathedral in capitals) near the centre
        House c{p.cityX + 0.2f, p.cityY - 0.3f, capital ? 1.4f : 0.9f, capital ? 1.0f : 0.7f, Color{90, 96, 110, 255}, 1};
        T.push_back(c);
        std::sort(T.begin(), T.end(), [](const House& a, const House& b) { return a.y < b.y; });
    }
}

void MapRenderer::DrawTowns(World& w, const Camera2D& cam) {
    if (cam.zoom < 2.6f) return;
    float a = std::clamp((cam.zoom - 2.6f) / 0.8f, 0.f, 1.f);
    unsigned char A = (unsigned char)(255 * a);
    Vector2 tl = GetScreenToWorld2D({0, 0}, cam), br = GetScreenToWorld2D({(float)GetScreenWidth(), (float)GetScreenHeight()}, cam);
    for (auto& p : w.provinces) {
        if (p.sea || p.cityX < tl.x - 15 || p.cityX > br.x + 15 || p.cityY < tl.y - 15 || p.cityY > br.y + 15) continue;
        float snow = (size_t)p.id < provSnow_.size() ? provSnow_[p.id] : 0.f;
        // fortifications
        if (p.fort > 0) {
            float rr = 0.7f * std::sqrt((float)towns_[p.id].size()) + 1.2f;
            DrawPolyLinesEx({p.cityX, p.cityY}, 6 + p.fort, rr, 15.f, 0.22f + 0.05f * p.fort, Color{70, 64, 56, A});
        }
        for (auto& h : towns_[p.id]) {
            Color wall{(unsigned char)158, (unsigned char)154, (unsigned char)146, A};
            Color roof = h.roof;
            if (snow > 0.3f) roof = Color{(unsigned char)(roof.r + (236 - roof.r) * 0.7f), (unsigned char)(roof.g + (238 - roof.g) * 0.7f), (unsigned char)(roof.b + (244 - roof.b) * 0.7f), 255};
            roof.a = A;
            DrawRectangleRec({h.x - h.w / 2 + 0.12f, h.y - h.h / 2 + 0.12f, h.w, h.h}, Color{0, 0, 0, (unsigned char)(70 * a)});  // shadow
            DrawRectangleRec({h.x - h.w / 2, h.y - h.h / 2, h.w, h.h}, wall);
            DrawRectangleRec({h.x - h.w / 2, h.y - h.h / 2, h.w, h.h * 0.55f}, roof);
            if (h.kind == 1) {  // church tower with spire
                DrawRectangleRec({h.x + h.w / 2 - 0.35f, h.y - h.h / 2 - 0.6f, 0.35f, h.h + 0.6f}, Color{140, 136, 128, A});
                DrawTriangle({h.x + h.w / 2 - 0.175f, h.y - h.h / 2 - 1.3f}, {h.x + h.w / 2 - 0.4f, h.y - h.h / 2 - 0.55f},
                             {h.x + h.w / 2 + 0.05f, h.y - h.h / 2 - 0.55f}, Color{80, 110, 100, A});
            }
        }
    }
}

// ---------------------------------------------------------------------------
static Color3 Lerp3(Color3 a, Color3 b, float t) {
    t = std::clamp(t, 0.f, 1.f);
    return Color3{(uint8_t)(a.r + (b.r - a.r) * t), (uint8_t)(a.g + (b.g - a.g) * t), (uint8_t)(a.b + (b.b - a.b) * t)};
}

void MapRenderer::UpdateLut(World& w, MapMode mode, ProvinceId hovered, ProvinceId selected) {
    std::fill(lut_.begin(), lut_.end(), 0);
    auto set = [&](int id, int row, Color3 c, uint8_t a) {
        size_t o = ((size_t)row * lutW_ + id) * 4;
        lut_[o] = c.r; lut_[o + 1] = c.g; lut_[o + 2] = c.b; lut_[o + 3] = a;
    };
    CountryId pov = w.player >= 0 ? w.player : kNone;
    if (selected >= 0 && w.provinces[selected].owner >= 0 && (mode == MapMode::Diplomacy) && (w.observerMode || pov < 0))
        pov = w.provinces[selected].owner;
    static const Color3 resCol[GoodCount] = {{220, 200, 80}, {60, 120, 50}, {110, 110, 130}, {40, 40, 40}, {150, 100, 60}, {235, 235, 230},
                                             {140, 30, 70}, {200, 200, 120}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}};
    double maxPop = 1;
    for (auto& p : w.provinces) if (!p.sea) maxPop = std::max(maxPop, p.population);
    for (auto& p : w.provinces) {
        if (p.id >= lutW_) break;
        if (p.sea) continue;
        Color3 fill{128, 128, 128};
        uint8_t a = 255;
        const Country* owner = p.owner >= 0 ? &w.countries[p.owner] : nullptr;
        switch (mode) {
            case MapMode::Political:
                if (owner) fill = owner->color; else a = 0;
                break;
            case MapMode::Terrain: a = 0; break;
            case MapMode::Culture: fill = w.cultures[p.culture].color; break;
            case MapMode::Religion: fill = w.religions[p.religion].color; break;
            case MapMode::Population: {
                float t = (float)(std::log(p.population / 50000.0 + 1) / std::log(maxPop / 50000.0 + 1));
                fill = t < 0.5f ? Lerp3({250, 240, 180}, {235, 150, 50}, t * 2) : Lerp3({235, 150, 50}, {150, 20, 20}, (t - 0.5f) * 2);
                break;
            }
            case MapMode::Diplomacy: {
                if (!owner || pov < 0) { fill = {150, 150, 150}; break; }
                CountryId o = p.owner;
                if (o == pov) fill = {60, 180, 60};
                else if (w.IsSubjectOf(o, pov)) fill = {140, 220, 120};
                else if (w.IsSubjectOf(pov, o)) fill = {200, 170, 60};
                else if (w.AtWar(pov, o)) fill = {210, 40, 40};
                else if (w.Allied(pov, o)) fill = {70, 120, 230};
                else if (w.Rel(pov, o).rival) fill = {230, 130, 40};
                else if (w.Rel(pov, o).embargo || w.Rel(o, pov).embargo) fill = {150, 70, 170};
                else if (w.HasAccess(pov, o)) fill = {80, 200, 200};
                else if (w.HasTruce(pov, o)) fill = {120, 110, 100};
                else {
                    float op = w.Opinion(o, pov);
                    fill = op >= 0 ? Lerp3({175, 175, 165}, {200, 230, 190}, op / 100.f) : Lerp3({175, 175, 165}, {235, 180, 170}, -op / 100.f);
                }
                break;
            }
            case MapMode::Resources: fill = resCol[p.resource]; break;
            case MapMode::Supply: {
                double lim = (6.0 + p.population / 100000.0 * 2.0) * w.terrains[(int)p.terrain].supply;
                fill = Lerp3({200, 50, 40}, {60, 170, 60}, (float)(lim / 30.0));
                break;
            }
            default: break;
        }
        set(p.id, 0, fill, a);
        {
            Season se = w.SeasonAt(p.id);
            set(p.id, 3, Color3{0, (uint8_t)(se.mud * 255), 0}, (uint8_t)(se.snow * 255));
            if ((size_t)p.id < provSnow_.size()) provSnow_[p.id] = se.snow;
        }
        int o = p.owner + 1;
        set(p.id, 1, Color3{(uint8_t)(o & 0xFF), (uint8_t)(o >> 8), 0}, 255);
        if (p.controller != p.owner && p.controller >= 0 && (mode == MapMode::Political || mode == MapMode::Diplomacy))
            set(p.id, 2, w.countries[p.controller].color, 255);
    }
    UpdateTexture(lutTex_, lut_.data());
}

// ---------------------------------------------------------------------------
// labels
static std::string MapName(const Country& c) {
    std::string n = c.name;
    for (const char* pre : {"Kingdom of ", "Electorate of ", "Duchy of ", "Sultanate of ", "Regency of ", "Beylik of "})
        if (n.rfind(pre, 0) == 0) n = n.substr(std::strlen(pre));
    std::string out;
    for (size_t i = 0; i < n.size(); ++i) {
        unsigned char ch = (unsigned char)n[i];
        if (ch == 0xC3 && i + 1 < n.size()) {  // 2-byte Latin-1 range: uppercase by clearing bit 5
            unsigned char nx = (unsigned char)n[i + 1];
            if (nx >= 0xA0 && nx <= 0xBE && nx != 0xB7) nx -= 0x20;
            out += (char)ch;
            out += (char)nx;
            ++i;
        } else {
            out += (char)std::toupper(ch);
        }
    }
    return out;
}

void MapRenderer::ComputeLabels(World& w) {
    labels_.clear();
    std::vector<int> cluster(w.provinces.size(), -1);
    for (auto& c : w.countries) {
        if (!c.alive) continue;
        // largest connected group of provinces
        std::vector<std::vector<int>> groups;
        for (auto& p : w.provinces) {
            if (p.sea || p.owner != c.id || cluster[p.id] == (int)c.id * 10000 + 9999) continue;
        }
        std::vector<char> seen(w.provinces.size(), 0);
        for (auto& p : w.provinces) {
            if (p.sea || p.owner != c.id || seen[p.id]) continue;
            std::vector<int> g;
            std::vector<int> st = {p.id};
            seen[p.id] = 1;
            while (!st.empty()) {
                int u = st.back(); st.pop_back();
                g.push_back(u);
                for (int v : w.provinces[u].neighbors)
                    if (!seen[v] && !w.provinces[v].sea && w.provinces[v].owner == c.id && !w.IsStrait(u, v)) { seen[v] = 1; st.push_back(v); }
            }
            groups.push_back(g);
        }
        if (groups.empty()) continue;
        auto pixelsOf = [&](const std::vector<int>& g) { double s = 0; for (int i : g) s += w.provinces[i].pixels; return s; };
        auto& g = *std::max_element(groups.begin(), groups.end(), [&](auto& a, auto& b) { return pixelsOf(a) < pixelsOf(b); });
        double sw = 0, mx = 0, my = 0;
        for (int i : g) { auto& p = w.provinces[i]; sw += p.pixels; mx += p.cx * p.pixels; my += p.cy * p.pixels; }
        if (sw <= 0) continue;
        mx /= sw; my /= sw;
        double cxx = 0, cyy = 0, cxy = 0;
        for (int i : g) {
            auto& p = w.provinces[i];
            double dx = p.cx - mx, dy = p.cy - my;
            double bw = p.maxX - p.minX, bh = p.maxY - p.minY;
            cxx += p.pixels * (dx * dx + bw * bw / 16.0);
            cyy += p.pixels * (dy * dy + bh * bh / 16.0);
            cxy += p.pixels * dx * dy;
        }
        cxx /= sw; cyy /= sw; cxy /= sw;
        double tr = cxx + cyy, det = cxx * cyy - cxy * cxy;
        double l1 = tr / 2 + std::sqrt(std::max(0.0, tr * tr / 4 - det));
        double l2 = tr / 2 - std::sqrt(std::max(0.0, tr * tr / 4 - det));
        double ang = 0.5 * std::atan2(2 * cxy, cxx - cyy) * RAD2DEG;
        if (ang > 90) ang -= 180;
        if (ang < -90) ang += 180;
        ang = std::clamp(ang, -40.0, 40.0);
        double major = std::sqrt(std::max(1.0, l1)), minor = std::sqrt(std::max(1.0, l2));
        std::string name = MapName(c);
        Vector2 ts = MeasureTextEx(labelFont_, name.c_str(), 1.0f, 0.15f);
        float size = (float)std::min(major * 2.7 / std::max(1.f, ts.x), minor * 1.3);
        size = std::max(size, 5.f);
        // keep the label center on land of this country
        ProvinceId at = w.map.At((int)mx, (int)my);
        if (at >= (int)w.provinces.size() || w.provinces[at].owner != c.id) {
            // fall back to the largest province of the group
            int best = g[0];
            for (int i : g) if (w.provinces[i].pixels > w.provinces[best].pixels) best = i;
            mx = w.provinces[best].cx; my = w.provinces[best].cy;
        }
        CountryLabel L;
        L.country = c.id;
        L.pos = {(float)mx, (float)my};
        L.angle = (float)ang;
        L.size = size;
        L.valid = true;
        labels_.push_back(L);
    }
    labelsVersion_ = w.ownershipVersion;
    labelsDirty_ = false;
}

void MapRenderer::DrawLabels(World& w, const Camera2D& cam) {
    if (labelsDirty_ || labelsVersion_ != w.ownershipVersion) ComputeLabels(w);
    for (auto& L : labels_) {
        if (!w.countries[L.country].alive) continue;
        float screen = L.size * cam.zoom;
        float a = 1.f;
        if (screen < 11) a = std::max(0.f, (screen - 6) / 5);
        if (screen > 90) a = std::max(0.f, 1.f - (screen - 90) / 60);
        if (a <= 0.02f) continue;
        std::string name = MapName(w.countries[L.country]);
        Vector2 ts = MeasureTextEx(labelFont_, name.c_str(), L.size, L.size * 0.15f);
        Vector2 origin{ts.x / 2, ts.y / 2};
        DrawTextPro(labelFont_, name.c_str(), {L.pos.x + 0.6f / cam.zoom * 2, L.pos.y + 0.6f / cam.zoom * 2}, origin, L.angle, L.size,
                    L.size * 0.15f, Color{0, 0, 0, (unsigned char)(110 * a)});
        DrawTextPro(labelFont_, name.c_str(), L.pos, origin, L.angle, L.size, L.size * 0.15f, Color{25, 18, 12, (unsigned char)(215 * a)});
    }
}

void MapRenderer::DrawCities(World& w, const Camera2D& cam) {
    if (cam.zoom < 1.2f || cam.zoom > 3.2f) return;
    float r = 2.0f / cam.zoom;
    for (auto& p : w.provinces) {
        if (p.sea || p.owner < 0) continue;
        bool cap = w.countries[p.owner].capital == p.id;
        if (cap) {
            DrawRectangleV({p.cityX - r * 1.6f, p.cityY - r * 1.6f}, {r * 3.2f, r * 3.2f}, Color{30, 20, 10, 230});
            DrawRectangleV({p.cityX - r * 1.0f, p.cityY - r * 1.0f}, {r * 2.0f, r * 2.0f}, Color{240, 205, 90, 255});
        } else {
            DrawCircleV({p.cityX, p.cityY}, r * 1.2f, Color{30, 20, 10, 220});
            DrawCircleV({p.cityX, p.cityY}, r * 0.7f, Color{235, 225, 200, 255});
        }
    }
}

Vector2 MapRenderer::ArmyWorldPos(const World& w, const Army& a) const {
    const Province& p = w.provinces[a.location];
    Vector2 pos{p.cityX, p.cityY + 5};
    if (!a.path.empty() && a.battle == kNone) {
        const Province& n = w.provinces[a.path.front()];
        float len = w.EdgeKm(a.location, a.path.front());
        float t = len > 0 ? std::clamp(a.moveProgress / len, 0.f, 1.f) : 0.f;
        pos = Vector2Lerp(pos, {n.cityX, n.cityY + 5}, t);
    }
    return pos;
}

void MapRenderer::DrawPaths(World& w, const Camera2D& cam, const std::vector<ArmyId>& selectedArmies, float time) {
    for (auto& a : w.armies) {
        if (!a.alive || a.path.empty()) continue;
        bool mine = a.owner == w.player && !w.observerMode;
        bool sel = std::find(selectedArmies.begin(), selectedArmies.end(), a.id) != selectedArmies.end();
        if (!mine && !sel) continue;
        Color col = a.retreatDays > 0 ? Color{200, 200, 200, 220} : (sel ? Color{120, 255, 120, 255} : Color{70, 200, 70, 190});
        float th = (sel ? 2.6f : 1.6f) / cam.zoom;
        Vector2 prev = ArmyWorldPos(w, a);
        float dashLen = 8.f / cam.zoom, offset = std::fmod(time * 20.f / cam.zoom, dashLen * 2);
        for (size_t i = 0; i < a.path.size(); ++i) {
            const Province& p = w.provinces[a.path[i]];
            Vector2 nxt{p.cityX, p.cityY + 5};
            float len = Vector2Distance(prev, nxt);
            Vector2 dir = Vector2Normalize(Vector2Subtract(nxt, prev));
            for (float s = -offset; s < len; s += dashLen * 2) {
                float s0 = std::max(0.f, s), s1 = std::min(len, s + dashLen);
                if (s1 <= s0) continue;
                DrawLineEx(Vector2Add(prev, Vector2Scale(dir, s0)), Vector2Add(prev, Vector2Scale(dir, s1)), th, col);
            }
            if (i + 1 == a.path.size()) {
                Vector2 perp{-dir.y, dir.x};
                float ah = 7.f / cam.zoom;
                Vector2 tip = nxt;
                Vector2 b1 = Vector2Add(Vector2Subtract(tip, Vector2Scale(dir, ah)), Vector2Scale(perp, ah * 0.6f));
                Vector2 b2 = Vector2Subtract(Vector2Subtract(tip, Vector2Scale(dir, ah)), Vector2Scale(perp, ah * 0.6f));
                DrawTriangle(tip, b2, b1, col);
            }
            prev = nxt;
        }
    }
}

void MapRenderer::Draw(World& w, const Camera2D& cam, MapMode mode, ProvinceId hovered, ProvinceId selected,
                       const std::vector<ArmyId>& selectedArmies, float time) {
    UpdateLut(w, mode, hovered, selected);
    BeginShaderMode(shader_);
    float ms[2] = {(float)w.map.width, (float)w.map.height};
    SetShaderValue(shader_, locMapSize_, ms, SHADER_UNIFORM_VEC2);
    SetShaderValue(shader_, locZoom_, &cam.zoom, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shader_, locTime_, &time, SHADER_UNIFORM_FLOAT);
    float fill = mode == MapMode::Political ? (0.78f - 0.38f * std::clamp((cam.zoom - 2.f) / 4.f, 0.f, 1.f)) : 0.72f;
    SetShaderValue(shader_, locFill_, &fill, SHADER_UNIFORM_FLOAT);
    int sel = selected, hov = hovered;
    SetShaderValue(shader_, locSel_, &sel, SHADER_UNIFORM_INT);
    SetShaderValue(shader_, locHover_, &hov, SHADER_UNIFORM_INT);
    SetShaderValueTexture(shader_, locTerrain_, terrainTex_);
    SetShaderValueTexture(shader_, locLut_, lutTex_);
    DrawTexturePro(idTex_, {0, 0, (float)w.map.width, (float)w.map.height}, {0, 0, (float)w.map.width, (float)w.map.height}, {0, 0}, 0, WHITE);
    EndShaderMode();

    DrawGlyphs(w, cam);
    DrawTowns(w, cam);
    DrawCities(w, cam);
    if (mode == MapMode::Political || mode == MapMode::Diplomacy) DrawLabels(w, cam);
    DrawPaths(w, cam, selectedArmies, time);
}

ArmyId MapRenderer::ArmyAtScreen(Vector2 s) const {
    for (auto it = markers_.rbegin(); it != markers_.rend(); ++it)
        if (CheckCollisionPointRec(s, it->rect)) return it->army;
    return kNone;
}

static void DrawUnitSymbol(Rectangle r, UnitCategory cat, Color c) {
    DrawRectangleLinesEx(r, 1, c);
    if (cat == UnitCategory::Infantry) {
        DrawLineEx({r.x, r.y}, {r.x + r.width, r.y + r.height}, 1, c);
        DrawLineEx({r.x, r.y + r.height}, {r.x + r.width, r.y}, 1, c);
    } else if (cat == UnitCategory::Cavalry) {
        DrawLineEx({r.x, r.y + r.height}, {r.x + r.width, r.y}, 1, c);
    } else {
        DrawCircleV({r.x + r.width / 2, r.y + r.height / 2}, r.height * 0.25f, c);
    }
}

void MapRenderer::DrawOverlays(World& w, const Camera2D& cam, const std::vector<ArmyId>& selectedArmies, float time) {
    markers_.clear();
    const float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight();
    auto onScreen = [&](Vector2 s, float m) { return s.x > -m && s.y > -m && s.x < sw + m && s.y < sh + m; };

    // province names
    if (cam.zoom >= 2.4f) {
        float fs = std::min(22.f, 9.f + cam.zoom * 1.6f) * gSettings.mapTextScale;
        for (auto& p : w.provinces) {
            if (p.sea || p.owner < 0) continue;
            Vector2 s = GetWorldToScreen2D({p.cityX, p.cityY}, cam);
            if (!onScreen(s, 50)) continue;
            Vector2 ts = MeasureTextEx(textFont_, p.name.c_str(), fs, 0);
            Vector2 pos{s.x - ts.x / 2, s.y - ts.y - 3};
            DrawTextEx(textFont_, p.name.c_str(), {pos.x + 1, pos.y + 1}, fs, 0, Color{0, 0, 0, 150});
            DrawTextEx(textFont_, p.name.c_str(), pos, fs, 0, Color{250, 242, 220, 235});
        }
    } else if (cam.zoom < 2.4f && cam.zoom >= 1.2f) {
        // capitals only
        for (auto& c : w.countries) {
            if (!c.alive || c.capital < 0) continue;
            const Province& p = w.provinces[c.capital];
            Vector2 s = GetWorldToScreen2D({p.cityX, p.cityY}, cam);
            if (!onScreen(s, 50)) continue;
            float fs = 13.f * gSettings.mapTextScale;
            Vector2 ts = MeasureTextEx(textFont_, p.name.c_str(), fs, 0);
            DrawTextEx(textFont_, p.name.c_str(), {s.x - ts.x / 2 + 1, s.y + 5}, fs, 0, Color{0, 0, 0, 140});
            DrawTextEx(textFont_, p.name.c_str(), {s.x - ts.x / 2, s.y + 4}, fs, 0, Color{250, 242, 220, 220});
        }
    }

    // sieges
    for (auto& p : w.provinces) {
        if (p.sea || p.siegeBy == kNone || p.siegeProgress <= 0) continue;
        Vector2 s = GetWorldToScreen2D({p.cityX, p.cityY}, cam);
        if (!onScreen(s, 30)) continue;
        Rectangle bar{s.x - 14, s.y - 20, 28, 5};
        DrawRectangleRec(bar, Color{20, 15, 10, 220});
        DrawRectangleRec({bar.x + 1, bar.y + 1, (bar.width - 2) * std::min(1.f, p.siegeProgress / 100.f), bar.height - 2}, ToColor(w.countries[p.siegeBy].color));
        // little tower
        DrawRectangle((int)s.x - 4, (int)s.y - 31, 8, 9, Color{60, 55, 50, 230});
        DrawRectangle((int)s.x - 5, (int)s.y - 33, 3, 3, Color{60, 55, 50, 230});
        DrawRectangle((int)s.x + 2, (int)s.y - 33, 3, 3, Color{60, 55, 50, 230});
    }

    // battles
    for (auto& b : w.battles) {
        if (!b.active) continue;
        const Province& p = w.provinces[b.province];
        Vector2 s = GetWorldToScreen2D({p.cityX, p.cityY}, cam);
        if (!onScreen(s, 40)) continue;
        if (cam.zoom >= 5.0f) continue;  // the battle scene takes over
        float pulse = 1.f + 0.15f * std::sin(time * 6.f);
        DrawCircleV(s, 13 * pulse, Color{150, 20, 20, 200});
        DrawCircleLinesV(s, 13 * pulse, Color{255, 220, 150, 230});
        DrawLineEx({s.x - 7, s.y - 7}, {s.x + 7, s.y + 7}, 2.5f, Color{245, 240, 230, 255});
        DrawLineEx({s.x - 7, s.y + 7}, {s.x + 7, s.y - 7}, 2.5f, Color{245, 240, 230, 255});
        DrawLineEx({s.x - 9, s.y + 4}, {s.x - 4, s.y + 9}, 2.f, Color{245, 240, 230, 255});
        DrawLineEx({s.x + 9, s.y + 4}, {s.x + 4, s.y + 9}, 2.f, Color{245, 240, 230, 255});
    }

    // army markers (grouped per position)
    std::vector<int> stackCount(w.provinces.size(), 0);
    for (auto& a : w.armies) {
        if (!a.alive || a.regiments.empty()) continue;
        if (a.battle != kNone && cam.zoom >= 5.0f) continue;
        Vector2 wp = ArmyWorldPos(w, a);
        Vector2 s = GetWorldToScreen2D(wp, cam);
        if (!onScreen(s, 60)) continue;
        int stack = a.path.empty() ? stackCount[a.location]++ : 0;
        const Country& c = w.countries[a.owner];
        bool sel = std::find(selectedArmies.begin(), selectedArmies.end(), a.id) != selectedArmies.end();
        bool hostile = !w.observerMode && w.player >= 0 && w.AtWar(w.player, a.owner);
        float scale = std::clamp(0.75f + cam.zoom * 0.08f, 0.8f, 1.15f) * gSettings.uiScale;
        float bh = 20 * scale;
        int men = w.ArmyMen(a);
        char buf[32];
        if (men >= 10000) std::snprintf(buf, sizeof buf, "%.0fk", men / 1000.0);
        else std::snprintf(buf, sizeof buf, "%.1fk", men / 1000.0);
        float fs = 15.f * scale;
        Vector2 ts = MeasureTextEx(textFont_, buf, fs, 0);
        float bw = bh * 1.2f + bh * 0.9f + ts.x + 14;
        Rectangle r{s.x - bw / 2, s.y - bh / 2 + stack * (bh + 3), bw, bh};
        markers_.push_back({a.id, r});
        Color border = sel ? Color{255, 215, 80, 255} : hostile ? Color{230, 60, 50, 255} : Color{25, 20, 15, 255};
        DrawRectangleRec({r.x - 2, r.y - 2, r.width + 4, r.height + 4}, border);
        DrawRectangleRec(r, Color{38, 32, 26, 240});
        Rectangle flag{r.x + 2, r.y + 2, bh * 1.2f, r.height - 4};
        DrawFlagRL(flag, c.flag);
        // dominant category symbol
        int counts[3] = {0, 0, 0};
        for (auto& rg : a.regiments) counts[(int)w.unitTypes[rg.type].category]++;
        int dom = counts[1] > counts[0] ? 1 : 0;
        if (counts[2] > counts[dom]) dom = 2;
        Rectangle sym{flag.x + flag.width + 3, r.y + 4, bh * 0.9f, r.height - 8};
        DrawUnitSymbol(sym, (UnitCategory)dom, Color{235, 225, 200, 255});
        DrawTextEx(textFont_, buf, {r.x + r.width - ts.x - 4, r.y + (r.height - ts.y) / 2}, fs, 0,
                   a.retreatDays > 0 ? Color{180, 180, 180, 255} : Color{250, 240, 215, 255});
        // morale bar
        float m = w.ArmyMorale(a);
        DrawRectangleRec({r.x, r.y + r.height, r.width, 3}, Color{20, 15, 10, 230});
        DrawRectangleRec({r.x, r.y + r.height, r.width * m, 3}, m > 0.5f ? Color{90, 200, 90, 255} : m > 0.25f ? Color{230, 190, 60, 255} : Color{220, 60, 50, 255});
        if (a.general >= 0 && w.generals[a.general].fieldMarshal) {
            DrawCircleV({r.x + r.width - 1, r.y + 1}, 3.5f, Color{255, 210, 70, 255});
        }
    }
}

}  // namespace fh
