#pragma once
// Mondo: rumore, RNG, generazione procedurale (isola + villaggi + foreste).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <set>
#include <vector>

#include "defs.hpp"
#include "raylib.h"

static uint32_t hash32(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}
static float hrand(int x, int y, uint32_t s) {
    return (hash32((uint32_t)x * 374761393u + (uint32_t)y * 668265263u + s * 2246822519u) & 0xFFFFFF) / 16777215.f;
}
static float vnoise(float x, float y, uint32_t s) {
    int xi = (int)floorf(x), yi = (int)floorf(y);
    float fx = x - xi, fy = y - yi;
    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    float a = hrand(xi, yi, s), b = hrand(xi + 1, yi, s), c = hrand(xi, yi + 1, s), d = hrand(xi + 1, yi + 1, s);
    return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}
static float fbm(float x, float y, uint32_t s) {
    float a = 0.5f, f = 1, r = 0;
    for (int o = 0; o < 4; o++) { r += a * vnoise(x * f, y * f, s + o * 101); f *= 2; a *= 0.5f; }
    return r / 0.9375f;
}

struct Rng {
    uint64_t s;
    explicit Rng(uint64_t seed = 1) : s(seed * 2654435761ULL + 88172645463325252ULL) {}
    uint32_t next() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return (uint32_t)(s >> 11); }
    float f() { return (next() & 0xFFFFFF) / 16777216.f; }
    int i(int n) { return n <= 0 ? 0 : (int)(next() % (uint32_t)n); }
    int r(int a, int b) { return a + i(b - a + 1); }
};

struct Obj {
    uint8_t type = O_NONE;
    int16_t x = 0, y = 0;
    uint8_t w = 1, h = 1;
    int16_t hp = 0;
    int32_t state = 0;  // cespuglio: 1 = bacche; casa: giorno dell'ultimo saccheggio
    float t = 0;
};

struct CarSpawn { float x, z, angle; int color; };
struct World {
    std::vector<uint8_t> tile, reserved;
    std::vector<CarSpawn> carSpawns;
    std::vector<Obj> objs;
    std::vector<int> grid, dirty;
    std::set<int> fires;
    float spawnX = 96, spawnZ = 96;
    Texture2D mini{};
    bool hasMini = false;

    World() { clear(); }
    void clear() {
        tile.assign(MAPW * MAPH, T_WATER);
        reserved.assign(MAPW * MAPH, 0);
        grid.assign(MAPW * MAPH, -1);
        objs.clear(); dirty.clear(); fires.clear(); carSpawns.clear();
    }
    bool inb(int x, int y) const { return x >= 0 && y >= 0 && x < MAPW && y < MAPH; }
    uint8_t tileAt(int x, int y) const { return inb(x, y) ? tile[y * MAPW + x] : (uint8_t)T_WATER; }
    int objAt(int x, int y) const { return inb(x, y) ? grid[y * MAPW + x] : -1; }
    bool solid(int x, int y) const {
        if (!inb(x, y) || tile[y * MAPW + x] == T_WATER) return true;
        int o = grid[y * MAPW + x];
        if (o < 0) return false;
        const Obj& ob = objs[o];
        uint8_t t = ob.type;
        if (t == O_HOUSE) {
            // L'interno resta percorribile; il varco sud e' bloccato finche'
            // la porta ha durabilita' positiva. hp < 0 indica porta aperta,
            // hp == 0 porta sfondata.
            bool inside = x > ob.x && x < ob.x + ob.w - 1 &&
                          y > ob.y && y < ob.y + ob.h - 1;
            bool doorway = x == ob.x + ob.w / 2 && y == ob.y + ob.h - 1 && ob.hp <= 0;
            return !(inside || doorway);
        }
        return t == O_TREE || t == O_ROCK || t == O_CRATE || t == O_WALL;
    }
    bool validSpawn(int x, int y) const { return inb(x, y) && !solid(x, y); }

    void unplace(int id) {
        Obj& o = objs[id];
        if (o.type == O_NONE) return;
        for (int j = o.y; j < o.y + o.h; j++)
            for (int i = o.x; i < o.x + o.w; i++)
                if (inb(i, j) && grid[j * MAPW + i] == id) grid[j * MAPW + i] = -1;
        fires.erase(id);
    }
    void place(int id) {
        Obj& o = objs[id];
        if (o.type == O_NONE) return;
        for (int j = o.y; j < o.y + o.h; j++)
            for (int i = o.x; i < o.x + o.w; i++)
                if (inb(i, j)) grid[j * MAPW + i] = id;
        if (o.type == O_FIRE) fires.insert(id);
    }
    void setObj(int id, const Obj& o) {
        if (id >= (int)objs.size()) objs.resize(id + 1);
        unplace(id);
        objs[id] = o;
        place(id);
    }
    int addObj(const Obj& o) {
        for (int i = 0; i < (int)objs.size(); i++)
            if (objs[i].type == O_NONE) { setObj(i, o); return i; }
        objs.push_back(Obj());
        int id = (int)objs.size() - 1;
        setObj(id, o);
        return id;
    }
    void touch(int id) { dirty.push_back(id); }
    void kill(int id) { unplace(id); objs[id].type = O_NONE; touch(id); }

    void fixSpawn() {
        int sx = (int)spawnX, sy = (int)spawnZ;
        for (int r = 0; r < 60; r++)
            for (int dy = -r; dy <= r; dy++)
                for (int dx = -r; dx <= r; dx++)
                    if (std::max(std::abs(dx), std::abs(dy)) == r && validSpawn(sx + dx, sy + dy)) {
                        spawnX = sx + dx + 0.5f; spawnZ = sy + dy + 0.5f;
                        return;
                    }
    }

    void gen(uint32_t seed) {
        clear();
        Rng rng(seed);
        for (int y = 0; y < MAPH; y++)
            for (int x = 0; x < MAPW; x++) {
                float d = hypotf(x - MAPW / 2.f, y - MAPH / 2.f) / (MAPW / 2.f);
                float e = fbm(x / 34.f, y / 34.f, seed) * 1.1f - d * d * 0.50f + 0.19f;
                if (fbm(x / 13.f, y / 13.f, seed + 7) > 0.70f && d < 0.6f) e -= 0.3f;
                uint8_t t;
                if (e < 0.34f) t = T_WATER;
                else if (e < 0.385f) t = T_SAND;
                else t = (fbm(x / 18.f, y / 18.f, seed + 55) < 0.36f) ? T_DIRT : T_GRASS;
                tile[y * MAPW + x] = t;
            }
        auto freeRect = [&](int x, int y, int w, int h, int m) {
            for (int j = y - m; j < y + h + m; j++)
                for (int i = x - m; i < x + w + m; i++) {
                    if (!inb(i, j)) return false;
                    uint8_t t = tile[j * MAPW + i];
                    if (t == T_WATER || t == T_SAND || grid[j * MAPW + i] >= 0) return false;
                }
            return true;
        };
        auto cobble = [&](int x, int y) {
            if (inb(x, y) && tile[y * MAPW + x] != T_WATER && grid[y * MAPW + x] < 0) {
                tile[y * MAPW + x] = T_COBBLE;
                reserved[y * MAPW + x] = 1;
            }
        };
        std::vector<std::pair<int, int>> vill;
        for (int att = 0; att < 800 && vill.size() < 14; att++) {
            int cx = rng.r(18, MAPW - 19), cy = rng.r(18, MAPH - 19);
            if (!freeRect(cx - 1, cy - 1, 3, 3, 0)) continue;
            bool far = true;
            for (auto& v : vill)
                if (hypotf((float)(v.first - cx), (float)(v.second - cy)) < 30) far = false;
            if (!far) continue;
            vill.push_back({cx, cy});
            int nh = rng.r(3, 6), placed = 0;
            for (int k = 0; k < 60 && placed < nh; k++) {
                // Case un po' piu' grandi e di misure piu' varie: dentro il
                // personaggio non deve riempire tutta la stanza.
                int hw = rng.r(5, 7), hh = rng.r(4, 5);
                int hx = cx + rng.r(-13, 13) - hw / 2, hy = cy + rng.r(-10, 10) - hh / 2;
                if (!freeRect(hx, hy, hw, hh, 2)) continue;
                Obj o;
                o.type = O_HOUSE; o.x = (int16_t)hx; o.y = (int16_t)hy; o.w = (uint8_t)hw; o.h = (uint8_t)hh;
                o.hp = DOOR_MAX_DURABILITY; // durabilita' della porta d'ingresso
                o.state = -99;              // giorno dell'ultimo saccheggio
                addObj(o);
                placed++;
                for (int j = hy - 1; j <= hy + hh + 1; j++)
                    for (int i = hx - 1; i <= hx + hw; i++)
                        if (inb(i, j)) reserved[j * MAPW + i] = 1;
                for (int j = hy + hh; j <= hy + hh + 1; j++)
                    for (int i = hx - 1; i <= hx + hw; i++) cobble(i, j);
                int px = hx + hw / 2, py = hy + hh + 1;
                while (px != cx) { cobble(px, py); px += (cx > px) ? 1 : -1; }
                while (py != cy) { cobble(px, py); py += (cy > py) ? 1 : -1; }
                if (rng.f() < 0.45f) {
                    // Cassa davanti alla casa, sul lato della porta e del
                    // sentiero: prima stava incollata al muro est, spesso
                    // nascosta dietro la casa e confusa con le assi.
                    const int cand[4][2] = {{hx + hw, hy + hh}, {hx - 1, hy + hh},
                                            {hx + hw - 1, hy + hh}, {hx + hw, hy + hh - 1}};
                    for (auto& q : cand) {
                        int qx = q[0], qy = q[1];
                        if (inb(qx, qy) && grid[qy * MAPW + qx] < 0 && tile[qy * MAPW + qx] != T_WATER) {
                            Obj c;
                            c.type = O_CRATE; c.x = (int16_t)qx; c.y = (int16_t)qy; c.state = 1;
                            addObj(c);
                            break;
                        }
                    }
                }
            }
        }
        // alberi, rocce, cespugli
        for (int y = 1; y < MAPH - 1; y++)
            for (int x = 1; x < MAPW - 1; x++) {
                int i = y * MAPW + x;
                if (grid[i] >= 0 || reserved[i] || (tile[i] != T_GRASS && tile[i] != T_DIRT)) continue;
                float f = fbm(x / 9.f, y / 9.f, seed + 300), r = hrand(x, y, seed + 9);
                Obj o;
                o.x = (int16_t)x; o.y = (int16_t)y;
                if ((f > 0.56f && r < 0.40f) || (f > 0.45f && r < 0.02f)) { o.type = O_TREE; o.hp = 6; }
                else if (r > 0.992f) { o.type = O_ROCK; o.hp = 8; }
                else if (r > 0.975f) { o.type = O_BUSH; o.state = 1; }
                else continue;
                addObj(o);
            }
        // Auto sparse per la mappa: vicino ai villaggi e lungo i sentieri,
        // in punti liberi dove si puo' partire senza incastrarsi subito.
        for (int att = 0; att < 900 && (int)carSpawns.size() < 16; att++) {
            int cx, cy;
            if (!vill.empty() && rng.f() < 0.75f) {
                auto& v = vill[rng.i((int)vill.size())];
                cx = v.first + rng.r(-16, 16); cy = v.second + rng.r(-13, 13);
            } else { cx = rng.r(10, MAPW - 11); cy = rng.r(10, MAPH - 11); }
            bool ok = true;
            for (int j = cy - 1; j <= cy + 1 && ok; j++)
                for (int i = cx - 1; i <= cx + 1 && ok; i++) {
                    if (!inb(i, j)) { ok = false; break; }
                    uint8_t t = tile[j * MAPW + i];
                    if (t == T_WATER || t == T_SAND) ok = false;
                    int o = grid[j * MAPW + i];
                    if (o >= 0 && objs[o].type != O_BUSH) ok = false;
                }
            if (!ok) continue;
            bool far = true;
            for (auto& c : carSpawns)
                if (hypotf(c.x - cx, c.z - cy) < 14.f) far = false;
            if (!far) continue;
            CarSpawn cs;
            cs.x = cx + 0.5f; cs.z = cy + 0.5f;
            cs.angle = rng.i(8) * 0.7853981f;
            cs.color = rng.i(6);
            carSpawns.push_back(cs);
        }
        if (!vill.empty()) { spawnX = vill[0].first + 0.5f; spawnZ = vill[0].second + 0.5f; }
        else { spawnX = MAPW / 2.f; spawnZ = MAPH / 2.f; }
        fixSpawn();
    }

    void buildMini() {
        Image im = GenImageColor(MAPW, MAPH, BLACK);
        Color* d = (Color*)im.data;
        for (int i = 0; i < MAPW * MAPH; i++) {
            switch (tile[i]) {
                case T_GRASS: d[i] = Color{84, 160, 58, 255}; break;
                case T_DIRT: d[i] = Color{150, 96, 64, 255}; break;
                case T_SAND: d[i] = Color{222, 200, 130, 255}; break;
                case T_WATER: d[i] = Color{52, 96, 190, 255}; break;
                default: d[i] = Color{130, 130, 138, 255}; break;
            }
        }
        for (auto& o : objs) {
            if (o.type != O_TREE && o.type != O_HOUSE) continue;
            Color c = o.type == O_TREE ? Color{26, 88, 48, 255} : Color{210, 70, 60, 255};
            for (int j = o.y; j < o.y + o.h; j++)
                for (int i = o.x; i < o.x + o.w; i++)
                    if (inb(i, j)) d[j * MAPW + i] = c;
        }
        if (hasMini) UnloadTexture(mini);
        mini = LoadTextureFromImage(im);
        UnloadImage(im);
        SetTextureFilter(mini, TEXTURE_FILTER_POINT);
        hasMini = true;
    }
};
