#pragma once
// Tutta la grafica e' generata via codice: nessun asset esterno da scaricare.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <vector>

#include "defs.hpp"
#include "raylib.h"

namespace art {

inline uint32_t hsh(int x, int y, int s) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
inline float rnd(int x, int y, int s) { return (hsh(x, y, s) & 0xFFFF) / 65535.f; }
inline Color rgb(int r, int g, int b, int a = 255) {
    return Color{(unsigned char)r, (unsigned char)g, (unsigned char)b, (unsigned char)a};
}
inline Color mixc(Color a, Color b, float t) {
    return rgb((int)(a.r + (b.r - a.r) * t), (int)(a.g + (b.g - a.g) * t), (int)(a.b + (b.b - a.b) * t), a.a);
}

// Palette per la pixel-art in stile ASCII
inline Color pal(char c) {
    switch (c) {
        case 'k': return rgb(28, 22, 38);
        case 'w': return rgb(250, 250, 245);
        case 'g': return rgb(170, 170, 178);
        case 'G': return rgb(104, 104, 116);
        case 's': return rgb(205, 215, 225);
        case 'b': return rgb(176, 118, 62);
        case 'B': return rgb(112, 70, 40);
        case 'o': return rgb(214, 160, 86);
        case 'y': return rgb(250, 210, 60);
        case 'r': return rgb(214, 52, 60);
        case 'R': return rgb(150, 36, 48);
        case 'l': return rgb(120, 200, 70);
        case 'n': return rgb(40, 120, 56);
        case 'c': return rgb(236, 226, 196);
        case 'u': return rgb(70, 110, 200);
        default: return Color{0, 0, 0, 0};
    }
}

struct Canvas {
    Image img;
    int w, h;
    Color* d;
    Canvas(int W, int H) : w(W), h(H) {
        img = GenImageColor(W, H, Color{0, 0, 0, 0});
        d = (Color*)img.data;
    }
    void px(int x, int y, Color c) {
        if (x >= 0 && y >= 0 && x < w && y < h) d[y * w + x] = c;
    }
    void rect(int x, int y, int ww, int hh, Color c) {
        for (int j = 0; j < hh; j++)
            for (int i = 0; i < ww; i++) px(x + i, y + j, c);
    }
    void disc(float cx, float cy, float r, Color c) {
        for (int y = (int)(cy - r - 1); y <= (int)(cy + r + 1); y++)
            for (int x = (int)(cx - r - 1); x <= (int)(cx + r + 1); x++) {
                float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
                if (dx * dx + dy * dy <= r * r) px(x, y, c);
            }
    }
    void line(int x0, int y0, int x1, int y1, Color c, int th = 1) {
        int n = std::max(std::abs(x1 - x0), std::abs(y1 - y0));
        if (n == 0) { rect(x0, y0, th, th, c); return; }
        for (int i = 0; i <= n; i++) rect(x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * i / n, th, th, c);
    }
    void ascii(int ox, int oy, std::initializer_list<const char*> rows) {
        int y = 0;
        for (const char* r : rows) {
            for (int x = 0; r[x]; x++) {
                Color c = pal(r[x]);
                if (c.a) px(ox + x, oy + y, c);
            }
            y++;
        }
    }
    // contorno scuro attorno ai pixel opachi (look "SNES")
    void outline(int ox, int oy, int ww, int hh, Color o) {
        std::vector<Color> s(d, d + w * h);
        auto a = [&](int x, int y) { return x >= ox && y >= oy && x < ox + ww && y < oy + hh && s[y * w + x].a > 0; };
        for (int y = oy; y < oy + hh; y++)
            for (int x = ox; x < ox + ww; x++)
                if (s[y * w + x].a == 0 && (a(x - 1, y) || a(x + 1, y) || a(x, y - 1) || a(x, y + 1))) d[y * w + x] = o;
    }
    Texture2D toTex() {
        Texture2D t = LoadTextureFromImage(img);
        SetTextureFilter(t, TEXTURE_FILTER_POINT);
        SetTextureWrap(t, TEXTURE_WRAP_CLAMP);
        UnloadImage(img);
        return t;
    }
};

enum TerrainCell {
    TX_G0 = 0, TX_D0 = 4, TX_S0 = 6, TX_W0 = 8, TX_C0 = 10, TX_WALL = 12, TX_WIN = 13,
    TX_DOOR = 14, TX_ROOF = 15, TX_ROOFD = 16, TX_PLANK = 17, TX_CHIM = 18, TX_WHITE = 19,
    TX_ROOF0 = 20,  // 6 varianti tetto: 20..25
    TX_WALL0 = 26   // 6 varianti muro: 26..31
};
inline Rectangle cell(int idx) {
    return Rectangle{(float)((idx % 8) * 16), (float)((idx / 8) * 16), 16.f, 16.f};
}

struct Assets {
    Texture2D terrain{}, objs{}, icons{}, light{};
    Rectangle tree{0, 0, 24, 32}, rock{24, 0, 16, 12}, bush{40, 0, 16, 14}, bushB{56, 0, 16, 14};
    Rectangle crate{72, 0, 14, 14}, fire0{88, 0, 12, 16}, fire1{100, 0, 12, 16}, shadow{112, 0, 16, 8}, white{124, 12, 2, 2};
    Texture2D zsheet[3]{};
};
inline Assets A;

// ------------------------------------------------------------------ terreno
inline Texture2D makeTerrain() {
    Canvas cv(128, 128);
    auto fill = [&](int idx, auto fn) {
        int ox = (idx % 8) * 16, oy = (idx / 8) * 16;
        for (int y = 0; y < 16; y++)
            for (int x = 0; x < 16; x++) cv.px(ox + x, oy + y, fn(x, y));
    };
    for (int v = 0; v < 4; v++)
        fill(TX_G0 + v, [&](int x, int y) {
            float r = rnd(x, y, 10 + v);
            if (r < 0.10f) return rgb(52, 126, 48);
            if (r > 0.94f) return rgb(134, 208, 66);
            if (r > 0.86f) return rgb(106, 186, 58);
            return rgb(86, 168, 52);
        });
    for (int v = 0; v < 2; v++) {
        fill(TX_D0 + v, [&](int x, int y) {
            float r = rnd(x, y, 20 + v);
            if (r < 0.15f) return rgb(122, 62, 52);
            if (r > 0.90f) return rgb(186, 108, 76);
            return rgb(158, 86, 62);
        });
        fill(TX_S0 + v, [&](int x, int y) {
            float r = rnd(x, y, 30 + v);
            if (r < 0.12f) return rgb(204, 178, 112);
            if (r > 0.90f) return rgb(244, 226, 168);
            return rgb(224, 202, 134);
        });
        fill(TX_W0 + v, [&](int x, int y) {
            float r = rnd(x / 2, y, 40 + v);
            if (r > 0.88f) return rgb(126, 176, 238);
            if (r < 0.14f) return rgb(38, 78, 170);
            return rgb(52, 100, 196);
        });
        fill(TX_C0 + v, [&](int x, int y) {
            int g = 96 + (int)(rnd(x / 2, y / 2, 50 + v) * 96);
            if (rnd(x, y, 60 + v) > 0.88f) g -= 28;
            return rgb(g, g, g + 6);
        });
    }
    auto wallBase = [&](int x, int y) {
        int row = y / 4;
        if (y % 4 == 3) return rgb(112, 74, 42);
        if (rnd(x, y, 70) > 0.92f) return rgb(140, 98, 50);
        return (row % 2) ? rgb(190, 142, 72) : rgb(170, 122, 58);
    };
    fill(TX_WALL, wallBase);
    fill(TX_WIN, [&](int x, int y) {
        bool inWin = x >= 4 && x <= 11 && y >= 3 && y <= 11;
        if (!inWin) return wallBase(x, y);
        bool frame = x == 4 || x == 11 || y == 3 || y == 11 || x == 7 || x == 8 || y == 7;
        if (frame) return rgb(96, 62, 38);
        return (x + y) % 5 == 0 ? rgb(255, 236, 130) : rgb(250, 200, 40);
    });
    fill(TX_DOOR, [&](int x, int y) {
        bool door = x >= 3 && x <= 12 && y >= 2;
        if (!door) return wallBase(x, y);
        if (x == 10 && y == 9) return rgb(250, 210, 60);
        if (x == 7 || x == 8 || y == 2) return rgb(78, 50, 34);
        return rgb(104, 70, 46);
    });
    for (int k = 0; k < 2; k++)
        fill(TX_ROOF + k, [&](int x, int y) {
            int row = y / 4, off = (row % 2) * 4;
            int tx = (x + off) % 8;
            Color base = k == 0 ? rgb(188, 86, 82) : rgb(136, 62, 66);
            Color dark = k == 0 ? rgb(108, 42, 50) : rgb(84, 36, 46);
            if (y % 4 == 3 || tx == 7) return dark;
            float r = rnd(row, (x + off) / 8, 80);
            return mixc(base, r > 0.5f ? rgb(230, 130, 120) : rgb(120, 50, 56), 0.15f + (y % 4 == 0 ? 0.15f : 0.f));
        });
    fill(TX_PLANK, [&](int x, int y) {
        if (x % 5 == 4) return rgb(70, 52, 38);
        if (y % 8 == 0) return rgb(84, 62, 44);
        return rnd(x, y, 90) > 0.9f ? rgb(142, 112, 78) : rgb(122, 92, 62);
    });
    fill(TX_CHIM, [&](int x, int y) {
        int row = y / 4, off = (row % 2) * 4;
        if (y % 4 == 3 || (x + off) % 8 == 7) return rgb(90, 86, 92);
        return rnd(row, (x + off) / 8, 95) > 0.5f ? rgb(186, 182, 188) : rgb(150, 146, 154);
    });
    fill(TX_WHITE, [&](int, int) { return rgb(255, 255, 255); });
    // Varianti tetto: rosso, marrone, ardesia, muschio, terracotta, grigio.
    static const int roofCols[6][3] = {{188,86,82},{150,96,62},{92,110,150},
                                       {96,140,92},{214,120,64},{122,122,136}};
    for (int v = 0; v < 6; v++)
        fill(TX_ROOF0 + v, [&](int x, int y) {
            int row = y / 4, off = (row % 2) * 4;
            int tx = (x + off) % 8;
            Color base = rgb(roofCols[v][0], roofCols[v][1], roofCols[v][2]);
            if (y % 4 == 3 || tx == 7) return mixc(base, rgb(20, 16, 24), 0.45f);
            float r = rnd(row, (x + off) / 8, 80 + v);
            return mixc(base, r > 0.5f ? rgb(255, 255, 255) : rgb(0, 0, 0),
                        0.08f + (y % 4 == 0 ? 0.10f : 0.f));
        });
    // Varianti muro: legno, crema, rosa, azzurro, menta, lavanda,
    // con travi a vista marroni.
    static const int wallCols[6][3] = {{190,142,72},{236,220,190},{238,196,190},
                                       {196,216,238},{204,232,196},{226,210,240}};
    for (int v = 0; v < 6; v++)
        fill(TX_WALL0 + v, [&](int x, int y) {
            if (y % 8 == 7 || x % 8 == 7) return rgb(112, 74, 42);
            Color base = rgb(wallCols[v][0], wallCols[v][1], wallCols[v][2]);
            float r = rnd(x, y, 70 + v);
            if (r > 0.93f) return mixc(base, rgb(90, 60, 40), 0.25f);
            return mixc(base, rgb(255, 255, 255), (y % 8 == 0) ? 0.10f : 0.f);
        });
    return cv.toTex();
}

// ------------------------------------------------------------------ oggetti
inline void drawTree(Canvas& cv, int ox, int oy) {
    cv.rect(ox + 10, oy + 26, 4, 6, rgb(106, 66, 40));
    cv.rect(ox + 10, oy + 26, 1, 6, rgb(142, 94, 56));
    struct T { int top, h, half; };
    T ts[3] = {{1, 11, 6}, {8, 12, 8}, {15, 12, 10}};
    for (auto& t : ts)
        for (int r = 0; r < t.h; r++) {
            int half = 1 + r * t.half / t.h;
            for (int x = -half; x <= half; x++) {
                float n = rnd(x + 30, r + t.top * 3, 7);
                Color c;
                if (x < -half / 3) c = n > 0.7f ? rgb(90, 172, 72) : rgb(62, 144, 60);
                else if (x > half / 3) c = rgb(28, 92, 52);
                else c = n > 0.8f ? rgb(58, 136, 60) : rgb(40, 112, 56);
                if (r == t.h - 1) c = rgb(24, 76, 46);
                cv.px(ox + 12 + x, oy + t.top + r, c);
            }
        }
    cv.outline(ox, oy, 24, 32, rgb(16, 40, 36));
}


inline Texture2D makeObjs() {
    Canvas cv(128, 64);
    drawTree(cv, 0, 0);
    // roccia
    {
        int ox = 24, oy = 0;
        cv.disc(ox + 8, oy + 7, 5.2f, rgb(152, 152, 162));
        cv.disc(ox + 5.5f, oy + 8, 3.5f, rgb(142, 142, 152));
        cv.disc(ox + 10.5f, oy + 8, 3.5f, rgb(134, 134, 146));
        for (int y = 8; y < 12; y++)
            for (int x = 0; x < 16; x++) {
                Color& c = cv.d[(oy + y) * cv.w + ox + x];
                if (c.a) c = mixc(c, rgb(60, 60, 80), 0.28f);
            }
        cv.px(ox + 6, oy + 4, rgb(214, 214, 224));
        cv.px(ox + 7, oy + 4, rgb(214, 214, 224));
        cv.px(ox + 5, oy + 5, rgb(190, 190, 202));
        cv.outline(ox, oy, 16, 12, rgb(34, 30, 44));
    }
    // cespuglio (vuoto e con bacche)
    for (int b = 0; b < 2; b++) {
        int ox = 40 + b * 16, oy = 0;
        cv.disc(ox + 8, oy + 8.5f, 5.3f, rgb(44, 124, 56));
        cv.disc(ox + 4.5f, oy + 9.5f, 3.6f, rgb(40, 114, 52));
        cv.disc(ox + 11.5f, oy + 9.5f, 3.6f, rgb(40, 114, 52));
        cv.disc(ox + 7, oy + 6.5f, 3.2f, rgb(84, 174, 70));
        cv.px(ox + 5, oy + 7, rgb(130, 210, 90));
        cv.px(ox + 9, oy + 5, rgb(130, 210, 90));
        if (b == 1) {
            int bx[6] = {4, 8, 11, 6, 10, 7}, by[6] = {8, 6, 9, 11, 7, 9};
            for (int i = 0; i < 6; i++) {
                cv.px(ox + bx[i], oy + by[i], rgb(220, 40, 70));
                cv.px(ox + bx[i], oy + by[i] - 1, rgb(255, 130, 140));
            }
        }
        cv.outline(ox, oy, 16, 14, rgb(16, 46, 36));
    }
    // cassa
    {
        int ox = 72, oy = 0;
        cv.rect(ox, oy, 14, 14, rgb(176, 120, 64));
        cv.rect(ox, oy, 14, 2, rgb(206, 150, 84));
        cv.rect(ox + 1, oy + 1, 1, 12, rgb(112, 70, 40));
        cv.rect(ox + 12, oy + 1, 1, 12, rgb(112, 70, 40));
        cv.rect(ox + 1, oy + 12, 12, 1, rgb(112, 70, 40));
        cv.line(ox + 2, oy + 2, ox + 11, oy + 11, rgb(112, 70, 40));
        cv.line(ox + 11, oy + 2, ox + 2, oy + 11, rgb(112, 70, 40));
        // Banda gialla e croce rossa: si deve capire a colpo d'occhio che
        // e' una cassa di provviste, non un pezzo di muro o una barricata.
        cv.rect(ox + 1, oy + 6, 12, 2, rgb(250, 210, 60));
        cv.rect(ox + 6, oy + 3, 2, 8, rgb(250, 250, 245));
        cv.rect(ox + 4, oy + 5, 6, 2, rgb(214, 52, 60));
        cv.rect(ox + 6, oy + 3, 2, 8, rgb(214, 52, 60));
        cv.outline(ox, oy, 14, 14, rgb(34, 24, 30));
    }
    // falo' (2 frame)
    for (int f = 0; f < 2; f++) {
        int ox = 88 + f * 12, oy = 0;
        cv.line(ox + 1, oy + 14, ox + 10, oy + 11, rgb(112, 70, 40), 2);
        cv.line(ox + 1, oy + 11, ox + 10, oy + 14, rgb(140, 90, 52), 2);
        for (int r = 0; r < 10; r++) {
            int hw = (int)(3.2f * (1.f - r / 10.f)) + (r < 2 ? 1 : 0);
            int sway = f ? (r > 5 ? 1 : 0) : (r > 5 ? -1 : 0);
            for (int x = -hw; x <= hw; x++) cv.px(ox + 6 + x + sway, oy + 11 - r, rgb(240, 120, 30));
            for (int x = -hw + 1; x <= hw - 1; x++) cv.px(ox + 6 + x + sway, oy + 11 - r, rgb(255, 224, 90));
        }
        cv.outline(ox, oy, 12, 16, rgb(60, 24, 20));
    }
    // ombra
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 16; x++) {
            float dx = (x - 7.5f) / 8.f, dy = (y - 3.5f) / 4.f;
            if (dx * dx + dy * dy <= 1.f) cv.px(112 + x, y, rgb(0, 0, 0, 95));
        }
    cv.rect(124, 12, 2, 2, rgb(255, 255, 255));
    return cv.toTex();
}

// ------------------------------------------------------------------ icone 10x10
inline Texture2D makeIcons() {
    Canvas cv(10 * I_COUNT, 10);
    auto O = [&](int id) { return id * 10; };
    cv.ascii(O(I_WOOD), 0, {"..........", ".kkkkkkkk.", "kooBooBook", "kbbbbbbbbk", ".kkkkkkkk.", ".kkkkkkkk.", "kooBooBook", "kbbbbbbbbk", ".kkkkkkkk.", ".........."});
    cv.ascii(O(I_STONE), 0, {"..........", "...kkkk...", "..kggggk..", ".kgwggGgk.", ".kgggggGk.", "kgggGGggGk", "kggGGGGggk", ".kGGGGGGk.", "..kkkkkk..", ".........."});
    cv.ascii(O(I_CLOTH), 0, {"..........", ".kkkkkkkk.", "kwwwwwwwwk", "kwcccccwwk", "kwwwwwwwwk", "kwcccccwwk", "kwwwwwwwwk", ".kkkkkkkk.", "..........", ".........."});
    cv.ascii(O(I_SCRAP), 0, {"....kk....", "..k.ss.k..", "..kssssk..", ".kssGGssk.", "kssGkkGssk", "kssGkkGssk", ".kssGGssk.", "..kssssk..", "..k.ss.k..", "....kk...."});
    cv.ascii(O(I_BERRY), 0, {"....nl....", "...nnn....", ".kkk.kkk..", "krrrkrrrk.", "krwrkrwrk.", "krrrkrrrk.", ".kkk.kkk..", "..........", "..........", ".........."});
    cv.ascii(O(I_CAN), 0, {"..........", "..kkkkkk..", ".kssssssk.", ".kkkkkkkk.", ".kRRRRRRk.", ".kRwwwwRk.", ".kRRRRRRk.", ".kkkkkkkk.", ".kssssssk.", "..kkkkkk.."});
    cv.ascii(O(I_BANDAGE), 0, {"..........", "..........", ".kkkkkkkk.", "kwwwrrwwwk", "kwwrrrrwwk", "kwwwrrwwwk", ".kkkkkkkk.", "..........", "..........", ".........."});
    cv.ascii(O(I_AMMO), 0, {"..........", "..oo.oo.o.", ".kyykyykyk", ".kyykyykyk", ".kyykyykyk", ".kyykyykyk", ".kbbkbbkbk", ".kkkkkkkkk", "..........", ".........."});
    cv.ascii(O(I_FIRE), 0, {"....r.....", "...rro....", "..rroor...", "..rooyor..", ".rooyyoor.", ".rooyyoor.", "..rooooR..", ".BBBBBBBB.", "BbBbBbBbBB", ".........."});
    cv.ascii(O(I_WALL), 0, {"..........", "kkkkkkkkkk", "kbbbbbbbbk", "kBBBBBBBBk", "kbbbbbbbbk", "kBBBBBBBBk", "kbbbbbbbbk", "kBBBBBBBBk", "kkkkkkkkkk", ".........."});
    // armi disegnate con linee
    cv.line(O(I_BAT) + 2, 8, O(I_BAT) + 8, 2, pal('b'), 2);
    cv.rect(O(I_BAT) + 7, 1, 2, 3, pal('B'));
    cv.line(O(I_AXE) + 2, 8, O(I_AXE) + 7, 3, pal('B'), 1);
    cv.rect(O(I_AXE) + 5, 1, 4, 4, pal('g'));
    cv.rect(O(I_AXE) + 8, 1, 1, 4, pal('s'));
    cv.line(O(I_SPEAR) + 1, 9, O(I_SPEAR) + 7, 3, pal('B'), 1);
    cv.rect(O(I_SPEAR) + 7, 1, 2, 3, pal('s'));
    cv.px(O(I_SPEAR) + 9, 0, pal('s'));
    cv.rect(O(I_PISTOL) + 1, 3, 7, 3, pal('G'));
    cv.rect(O(I_PISTOL) + 1, 3, 7, 1, pal('g'));
    cv.rect(O(I_PISTOL) + 1, 6, 3, 3, pal('B'));
    cv.rect(O(I_SHOTGUN) + 0, 3, 10, 2, pal('G'));
    cv.rect(O(I_SHOTGUN) + 0, 3, 10, 1, pal('g'));
    cv.rect(O(I_SHOTGUN) + 5, 5, 5, 3, pal('b'));
    cv.rect(O(I_SHOTGUN) + 4, 5, 1, 2, pal('G'));
    cv.rect(O(I_RIFLE) + 0, 3, 10, 2, pal('G'));
    cv.rect(O(I_RIFLE) + 1, 2, 7, 1, pal('s'));
    cv.rect(O(I_RIFLE) + 6, 5, 2, 2, pal('B'));
    cv.rect(O(I_RIFLE) + 2, 5, 2, 3, pal('b'));
    // chiavi auto: anello + gambo con denti, giallo oro
    cv.disc(O(I_CARKEY) + 3.5f, 3.5f, 2.6f, pal('y'));
    cv.disc(O(I_CARKEY) + 3.5f, 3.5f, 1.2f, Color{0, 0, 0, 0});
    cv.line(O(I_CARKEY) + 5, 5, O(I_CARKEY) + 9, 9, pal('y'), 2);
    cv.rect(O(I_CARKEY) + 8, 6, 2, 1, pal('y'));
    cv.rect(O(I_CARKEY) + 6, 8, 2, 1, pal('y'));
    for (int i = 1; i < I_COUNT; i++) cv.outline(i * 10, 0, 10, 10, pal('k'));
    return cv.toTex();
}

inline Texture2D makeLight() {
    Image im = GenImageColor(64, 64, Color{0, 0, 0, 0});
    Color* d = (Color*)im.data;
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float dx = (x - 31.5f) / 32.f, dy = (y - 31.5f) / 32.f;
            float a = 1.f - std::sqrt(dx * dx + dy * dy);
            if (a < 0) a = 0;
            a = std::pow(a, 0.75f);
            d[y * 64 + x] = Color{255, 255, 255, (unsigned char)(a * 255)};
        }
    Texture2D t = LoadTextureFromImage(im);
    UnloadImage(im);
    SetTextureFilter(t, TEXTURE_FILTER_BILINEAR);
    return t;
}

// ------------------------------------------------------------------ personaggi
inline Color hairPal(int i) {
    static const Color t[N_HAIRCOL] = {rgb(40, 28, 24), rgb(110, 64, 32), rgb(214, 170, 80), rgb(200, 60, 40),
                                       rgb(230, 230, 235), rgb(60, 120, 220), rgb(170, 70, 200), rgb(40, 190, 130)};
    return t[i % N_HAIRCOL];
}
inline Color skinPal(int i) {
    static const Color t[N_SKIN] = {rgb(255, 224, 196), rgb(234, 182, 140), rgb(198, 134, 92), rgb(140, 90, 60), rgb(96, 60, 44)};
    return t[i % N_SKIN];
}
inline Color shirtPal(int i) {
    static const Color t[N_SHIRT] = {rgb(200, 50, 50), rgb(50, 110, 200), rgb(60, 170, 80), rgb(230, 200, 60),
                                     rgb(240, 240, 240), rgb(90, 90, 100), rgb(220, 110, 40), rgb(150, 70, 190)};
    return t[i % N_SHIRT];
}
inline Color pantsPal(int i) {
    static const Color t[N_PANTS] = {rgb(50, 70, 130), rgb(60, 60, 70), rgb(110, 80, 50), rgb(40, 100, 60), rgb(150, 150, 160), rgb(120, 40, 50)};
    return t[i % N_PANTS];
}

// dir: 0 fronte, 1 retro, 2 profilo (verso destra). fr: 0 fermo, 1/2 passo.
inline void charCell(Canvas& cv, int ox, int oy, int dir, int fr, Color skin, Color hair, Color shirt, Color pants,
                     Color shoe, int style, bool zom, Color eye) {
    auto R = [&](int x, int y, int w, int h, Color c) { cv.rect(ox + x, oy + y, w, h, c); };
    Color shirtD = mixc(shirt, rgb(0, 0, 0), 0.25f), pantsD = mixc(pants, rgb(0, 0, 0), 0.25f);
    Color hairD = mixc(hair, rgb(0, 0, 0), 0.3f), skinD = mixc(skin, rgb(0, 0, 0), 0.18f);
    if (dir == 2) {
        int lA = fr == 1 ? 5 : (fr == 2 ? 7 : 6), lB = fr == 1 ? 9 : (fr == 2 ? 7 : 8);
        int upA = fr == 1 ? 1 : 0, upB = fr == 2 ? 1 : 0;
        R(lA, 17, 2, 5 - upA, pantsD);
        R(lA, 22 - upA, 2, 1, shoe);
        R(lB, 17, 2, 5 - upB, pants);
        R(lB, 22 - upB, 2, 1, shoe);
        R(5, 10, 6, 7, shirt);
        R(5, 10, 1, 7, shirtD);
        R(5, 16, 6, 1, pantsD);
        R(4, 2, 8, 8, skin);
        if (style == 0) { R(4, 1, 8, 3, hair); R(4, 4, 3, 4, hair); }
        else if (style == 1) { R(4, 1, 8, 3, hair); R(4, 4, 3, 8, hair); }
        else if (style == 2) { R(4, 1, 8, 3, hair); R(10, 3, 3, 1, hairD); }
        else { R(6, 0, 4, 3, hair); R(4, 3, 2, 3, skinD); }
        R(9, 5, 1, 2, eye);
        if (zom) { R(8, 10, 5, 2, skin); R(8, 8, 1, 1, rgb(150, 30, 40)); }
        else { R(7, 10, 2, 3, shirtD); R(7, 13, 2, 2, skin); }
    } else {
        int upL = fr == 1 ? 1 : 0, upR = fr == 2 ? 1 : 0;
        R(5, 17, 3, 5 - upL, pantsD);
        R(5, 22 - upL, 3, 1, shoe);
        R(8, 17, 3, 5 - upR, pants);
        R(8, 22 - upR, 3, 1, shoe);
        R(4, 10, 8, 7, shirt);
        R(4, 16, 8, 1, pantsD);
        R(4, 10, 8, 1, shirtD);
        if (zom) {
            R(2, 9, 2, 6, skin);
            R(12, 9, 2, 6, skin);
            R(6, 12, 2, 1, skinD);
            R(9, 14, 1, 2, skinD);
        } else {
            R(2, 10, 2, 3, shirt);
            R(2, 13, 2, 2, skin);
            R(12, 10, 2, 3, shirt);
            R(12, 13, 2, 2, skin);
        }
        R(4, 2, 8, 8, skin);
        if (dir == 0) {
            if (style == 0) { R(4, 1, 8, 3, hair); R(4, 4, 1, 2, hair); R(11, 4, 1, 2, hair); }
            else if (style == 1) { R(4, 1, 8, 3, hair); R(3, 3, 2, 9, hair); R(11, 3, 2, 9, hair); }
            else if (style == 2) { R(4, 1, 8, 3, hair); R(4, 4, 8, 1, hairD); }
            else { R(7, 0, 2, 4, hair); }
            R(5, 6, 2, 1, eye);
            R(9, 6, 2, 1, eye);
            if (zom) R(6, 8, 4, 1, rgb(110, 24, 36));
        } else {
            if (style == 3) { R(7, 0, 2, 5, hair); R(4, 2, 8, 1, skinD); }
            else R(4, 2, 8, 8, hair);
            if (style == 1) R(4, 10, 8, 3, hair);
        }
    }
}

// kind: 0 giocatore, 1..3 zombie (camminatore, corridore, bruto)
inline Texture2D makeChar(const Look& L, int kind) {
    Canvas cv(48, 72);
    Color skin, hair, shirt, pants, shoe = rgb(58, 40, 40), eye = rgb(30, 24, 40);
    int style = L.hair;
    bool zom = kind > 0;
    if (!zom) { skin = skinPal(L.skin); hair = hairPal(L.hairCol); shirt = shirtPal(L.shirt); pants = pantsPal(L.pants); }
    else if (kind == 1) { skin = rgb(122, 172, 98); hair = rgb(60, 48, 40); shirt = rgb(112, 100, 124); pants = rgb(72, 78, 72); style = 0; eye = rgb(230, 40, 40); }
    else if (kind == 2) { skin = rgb(150, 176, 92); hair = rgb(200, 60, 40); shirt = rgb(176, 62, 62); pants = rgb(60, 60, 92); style = 3; eye = rgb(255, 200, 40); }
    else { skin = rgb(92, 128, 82); hair = rgb(40, 36, 36); shirt = rgb(66, 74, 62); pants = rgb(50, 50, 50); style = 0; eye = rgb(230, 40, 40); }
    for (int d = 0; d < 3; d++)
        for (int f = 0; f < 3; f++) {
            charCell(cv, f * 16, d * 24, d, f, skin, hair, shirt, pants, shoe, style, zom, eye);
            cv.outline(f * 16, d * 24, 16, 24, rgb(24, 18, 32));
        }
    return cv.toTex();
}

inline void init() {
    A.terrain = makeTerrain();
    A.objs = makeObjs();
    A.icons = makeIcons();
    A.light = makeLight();
    for (int k = 0; k < 3; k++) A.zsheet[k] = makeChar(Look{}, k + 1);
}

}  // namespace art
