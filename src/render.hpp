#pragma once
// Rendering 3D in terza persona: geometrie a blocchi + texture pixel-art su render target 480x270.
#include "client.hpp"

static RenderTexture2D rtScene, rtDark, rtFinal;
static vector<int> stampv;
static int frameNo = 0;
struct SE { float depth; int kind; void* ptr; };
static vector<SE> sprites;
static float spriteViewDepth(float x, float y, float z) {
    float fx = cam.target.x - cam.position.x;
    float fy = cam.target.y - cam.position.y;
    float fz = cam.target.z - cam.position.z;
    return (x - cam.position.x) * fx + (y - cam.position.y) * fy + (z - cam.position.z) * fz;
}

static Vector3 V(float x, float y, float z) { return Vector3{x, y, z}; }
static const Color WHT{255, 255, 255, 255};

static void texQuad(Texture2D t, float u0, float v0, float u1, float v1, Vector3 bl, Vector3 br, Vector3 tr, Vector3 tl, Color c) {
    rlSetTexture(t.id);
    rlBegin(RL_QUADS);
    rlColor4ub(c.r, c.g, c.b, c.a);
    rlTexCoord2f(u0, v1); rlVertex3f(bl.x, bl.y, bl.z);
    rlTexCoord2f(u1, v1); rlVertex3f(br.x, br.y, br.z);
    rlTexCoord2f(u1, v0); rlVertex3f(tr.x, tr.y, tr.z);
    rlTexCoord2f(u0, v0); rlVertex3f(tl.x, tl.y, tl.z);
    rlEnd();
    rlSetTexture(0);
}
// quad texturizzato: a=basso-sx, b=basso-dx, c=alto-dx, d=alto-sx
static void tq(Texture2D t, Rectangle s, Vector3 a, Vector3 b, Vector3 c, Vector3 d, Color col) {
    const float e = 0.02f;
    texQuad(t, (s.x + e) / t.width, (s.y + e) / t.height, (s.x + s.width - e) / t.width, (s.y + s.height - e) / t.height, a, b, c, d, col);
}
static void spriteQ(Texture2D t, Rectangle s, float x, float z, float w, float h, bool flip, Color c, float lift = 0.f) {
    const float e = 0.02f;
    float u0 = (s.x + e) / t.width, u1 = (s.x + s.width - e) / t.width, v0 = (s.y + e) / t.height, v1 = (s.y + s.height - e) / t.height;
    if (flip) std::swap(u0, u1);
    float hw = w * 0.5f;
    float lx = gRightX * hw, lz = gRightZ * hw;
    float ux = gUpX * h, uy = gUy * h, uz = gUpZ * h;
    texQuad(t, u0, v0, u1, v1,
            V(x - lx, lift, z - lz), V(x + lx, lift, z + lz),
            V(x + lx + ux, lift + uy, z + lz + uz),
            V(x - lx + ux, lift + uy, z - lz + uz), c);
}
static void shadowAt(float x, float z, float w) {
    Texture2D t = AS.objs;
    Rectangle s = AS.shadow;
    float u0 = s.x / t.width, u1 = (s.x + s.width) / t.width, v0 = s.y / t.height, v1 = (s.y + s.height) / t.height;
    float hw = w * 0.5f, hd = w * 0.25f;
    texQuad(t, u0, v0, u1, v1, V(x - hw, 0.02f, z + hd), V(x + hw, 0.02f, z + hd), V(x + hw, 0.02f, z - hd), V(x - hw, 0.02f, z - hd), WHT);
}
static void drawBox(int tx, float x0, float y0, float z0, float x1, float y1, float z1, Color top, Color front, Color side) {
    Texture2D T = AS.terrain;
    Rectangle r = art::cell(tx);
    tq(T, r, V(x0, y0, z1), V(x1, y0, z1), V(x1, y1, z1), V(x0, y1, z1), front);
    tq(T, r, V(x1, y0, z1), V(x1, y0, z0), V(x1, y1, z0), V(x1, y1, z1), side);
    tq(T, r, V(x0, y0, z0), V(x0, y0, z1), V(x0, y1, z1), V(x0, y1, z0), side);
    tq(T, r, V(x0, y1, z1), V(x1, y1, z1), V(x1, y1, z0), V(x0, y1, z0), top);
    tq(T, r, V(x1, y0, z0), V(x0, y0, z0), V(x0, y1, z0), V(x1, y1, z0), side);
}
// ------------------------------------------------------------ case: varianti
// Ogni casa ricava il suo stile dalla posizione (hash deterministico):
// stessa casa = stesso aspetto per host e client, senza dati extra in rete.
struct HouseStyle {
    Color wall, wallSide, wallBack, roof, roofBack, door, trim, floor, rug;
    int wallCell, roofCell;
    float height, roofH;
    int variant;
    bool chimney, porch;
    float chimneyX;
};
static HouseStyle houseStyle(const Obj& o) {
    uint32_t h = hash32((uint32_t)(o.x * 73856093) ^ (uint32_t)(o.y * 19349663) ^ 0x9e3779b9u);
    // Le tinte sono solo ombreggiatura: il colore vero sta nelle celle
    // texture TX_WALL0/TX_ROOF0, cosi' le case differiscono davvero.
    static const Color walls[3] = {{255,255,255,255},{224,224,230,255},{190,190,198,255}};
    static const Color doors[6] = {{132,82,48,255},{36,128,128,255},{178,48,52,255},
                                   {52,88,168,255},{58,138,74,255},{122,70,168,255}};
    static const Color floors[4] = {{184,150,104,255},{168,128,92,255},{196,164,120,255},{156,118,88,255}};
    static const Color rugs[5] = {{178,52,58,255},{52,96,168,255},{58,148,88,255},
                                  {196,140,44,255},{128,70,168,255}};
    HouseStyle st;
    st.variant = (int)(h % 6);
    st.wallCell = art::TX_WALL0 + st.variant;
    st.roofCell = art::TX_ROOF0 + (int)((h >> 3) % 6);
    st.wall = walls[0]; st.wallSide = walls[1]; st.wallBack = walls[2];
    st.roof = Color{255, 255, 255, 255};
    st.roofBack = Color{205, 205, 212, 255};
    st.door = doors[(h >> 6) % 6];
    Color trimBase = doors[(h >> 9) % 6];
    st.trim = Color{(unsigned char)((trimBase.r + 150) / 2), (unsigned char)((trimBase.g + 110) / 2),
                    (unsigned char)((trimBase.b + 80) / 2), 255};
    st.floor = floors[(h >> 12) % 4];
    st.rug = rugs[(h >> 15) % 5];
    st.height = 1.95f + ((h >> 18) % 3) * 0.13f;       // 1.95 / 2.08 / 2.21
    st.roofH = 0.85f + ((h >> 20) % 3) * 0.18f;        // pendenza del tetto
    st.chimney = ((h >> 22) % 3) != 2;
    st.chimneyX = ((h >> 24) & 1) ? 0.28f : 0.72f;
    st.porch = ((h >> 26) % 3) == 0;
    return st;
}

static void drawHouseInterior(const Obj& o, const HouseStyle& st) {
    Texture2D T = AS.terrain;
    float x0 = o.x, x1 = o.x + o.w, z0 = o.y, z1 = o.y + o.h;
    float mid = x0 + o.w / 2 + 0.5f;
    Color wallC{238, 233, 224, 255};
    tq(T, art::cell(art::TX_PLANK), V(x0 + 0.12f, 0.025f, z1 - 0.12f),
       V(x1 - 0.12f, 0.025f, z1 - 0.12f), V(x1 - 0.12f, 0.025f, z0 + 0.12f),
       V(x0 + 0.12f, 0.025f, z0 + 0.12f), st.floor);
    // Tappeto colorato al centro: cambia da casa a casa.
    float rw = std::min(2.2f, o.w - 2.2f), rd = std::min(1.5f, o.h - 2.0f);
    if (rw > 0.5f && rd > 0.4f)
        drawBox(art::TX_WHITE, mid - rw / 2, 0.03f, (z0 + z1) / 2 - rd / 2,
                mid + rw / 2, 0.055f, (z0 + z1) / 2 + rd / 2, st.rug, st.rug, st.rug);
    // Pareti basse e tetto rimosso: visuale leggibile mentre si esplora.
    drawBox(st.wallCell, x0, 0, z0, x1, 0.85f, z0 + 0.14f, wallC, wallC, wallC);
    drawBox(st.wallCell, x0, 0, z0, x0 + 0.14f, 0.85f, z1, wallC, wallC, wallC);
    drawBox(st.wallCell, x1 - 0.14f, 0, z0, x1, 0.85f, z1, wallC, wallC, wallC);
    drawBox(st.wallCell, x0, 0, z1 - 0.14f, mid - 0.48f, 0.85f, z1, wallC, wallC, wallC);
    drawBox(st.wallCell, mid + 0.48f, 0, z1 - 0.14f, x1, 0.85f, z1, wallC, wallC, wallC);
    drawBox(art::TX_PLANK, mid - 0.48f, 0, z1 - 0.12f, mid - 0.35f, 1.78f, z1 + 0.02f,
            WHT, st.trim, st.trim);
    drawBox(art::TX_PLANK, mid + 0.35f, 0, z1 - 0.12f, mid + 0.48f, 1.78f, z1 + 0.02f,
            WHT, st.trim, st.trim);
    if (o.hp > 0) DrawCubeV(V(mid, 0.84f, z1 - 0.075f), V(0.72f, 1.68f, 0.10f), st.door);
    // Arredi contro le pareti, disposizione diversa per variante.
    int layout = st.variant % 3;
    float bedX = layout == 1 ? x1 - 1.65f : x0 + 0.35f;
    float bedZ = layout == 2 ? z1 - 1.65f : z0 + 0.35f;
    drawBox(art::TX_PLANK, bedX, 0.10f, bedZ, bedX + 1.25f, 0.34f, bedZ + 1.25f,
            WHT, Color{118, 72, 48, 255}, Color{92, 54, 38, 255});
    drawBox(art::TX_WHITE, bedX + 0.06f, 0.35f, bedZ + 0.06f, bedX + 1.19f, 0.50f, bedZ + 1.19f,
            st.rug, st.rug, st.rug);
    drawBox(art::TX_WHITE, bedX + 0.10f, 0.50f, bedZ + 0.10f, bedX + 0.55f, 0.60f, bedZ + 0.45f,
            WHT, Color{240, 240, 235, 255}, Color{210, 210, 205, 255});
    float tabX = layout == 1 ? x0 + 0.40f : x1 - 1.40f;
    float tabZ = layout == 0 ? z1 - 1.20f : z0 + 0.40f;
    drawBox(art::TX_PLANK, tabX, 0.08f, tabZ, tabX + 1.0f, 0.66f, tabZ + 0.75f,
            WHT, Color{132, 82, 48, 255}, Color{102, 62, 40, 255});
    // Scaffale sulla parete nord con "barattoli" colorati.
    float shX = layout == 2 ? x0 + 0.35f : x1 - 1.75f;
    drawBox(art::TX_PLANK, shX, 0.05f, z0 + 0.20f, shX + 1.4f, 1.05f, z0 + 0.48f,
            WHT, Color{104, 68, 42, 255}, Color{84, 54, 34, 255});
    for (int i = 0; i < 4; i++) {
        Color jar = i % 2 ? Color{214, 52, 60, 255} : Color{250, 210, 60, 255};
        DrawCubeV(V(shX + 0.22f + i * 0.32f, 0.82f, z0 + 0.34f), V(0.16f, 0.26f, 0.16f), jar);
    }
    if (layout != 1) {  // stufa nell'angolo libero
        float sx = layout == 0 ? x0 + 0.55f : x1 - 0.55f;
        DrawCubeV(V(sx, 0.38f, z1 - 0.55f), V(0.55f, 0.76f, 0.55f), Color{62, 62, 70, 255});
        DrawCubeV(V(sx, 1.05f, z1 - 0.55f), V(0.16f, 0.60f, 0.16f), Color{44, 44, 52, 255});
    }
}

static void drawHouse(const Obj& o, int id) {
    (void)id;  // lo stile dipende solo dalla posizione, uguale per tutti
    HouseStyle st = houseStyle(o);
    if (scene == S_GAME && P[myId].used && pointInsideHouse(P[myId].rx, P[myId].rz, o)) {
        drawHouseInterior(o, st);
        return;
    }
    Texture2D T = AS.terrain;
    float x0 = o.x, x1 = o.x + o.w, z0 = o.y, z1 = o.y + o.h, H = st.height, zm = (z0 + z1) / 2;
    float R = (o.h * 0.5f + 0.35f) * st.roofH;
    // Basamento in pietra.
    drawBox(art::TX_CHIM, x0 - 0.07f, 0, z0 - 0.07f, x1 + 0.07f, 0.17f, z1 + 0.07f,
            Color{170, 170, 178, 255}, Color{140, 140, 150, 255}, Color{120, 120, 132, 255});
    for (int i = 0; i < o.w; i++) {
        if (i != o.w / 2) {
            tq(T, art::cell(st.wallCell),
               V(x0 + i, 0, z1), V(x0 + i + 1, 0, z1), V(x0 + i + 1, H, z1), V(x0 + i, H, z1), st.wall);
            // Finestre in posizioni diverse da casa a casa, sovrapposte al muro.
            bool win = (hash32((uint32_t)(o.x + i) * 374761393u ^ (uint32_t)o.y * 668265263u) % 3) != 0;
            if (win) {
                float wy0 = H * 0.40f, wy1 = H * 0.76f;
                tq(T, Rectangle{84, 19, 8, 9}, V(x0 + i + 0.29f, wy0, z1 + 0.012f),
                   V(x0 + i + 0.71f, wy0, z1 + 0.012f), V(x0 + i + 0.71f, wy1, z1 + 0.012f),
                   V(x0 + i + 0.29f, wy1, z1 + 0.012f), WHT);
                if (st.variant % 2 == 0) {  // persiane
                    DrawCubeV(V(x0 + i + 0.20f, (wy0 + wy1) / 2, z1 + 0.025f), V(0.13f, wy1 - wy0, 0.04f), st.trim);
                    DrawCubeV(V(x0 + i + 0.80f, (wy0 + wy1) / 2, z1 + 0.025f), V(0.13f, wy1 - wy0, 0.04f), st.trim);
                }
            }
        }
        tq(T, art::cell(st.wallCell), V(x0 + i + 1, 0, z0), V(x0 + i, 0, z0), V(x0 + i, H, z0), V(x0 + i + 1, H, z0), st.wallBack);
    }
    for (int j = 0; j < o.h; j++) {
        bool winE = (hash32((uint32_t)o.x * 374761393u ^ (uint32_t)(o.y + j) * 668265263u ^ 7u) % 3) != 0;
        bool winW = (hash32((uint32_t)o.x * 374761393u ^ (uint32_t)(o.y + j) * 668265263u ^ 13u) % 3) == 0;
        float wy0 = H * 0.40f, wy1 = H * 0.76f;
        tq(T, art::cell(st.wallCell), V(x1, 0, z0 + j + 1), V(x1, 0, z0 + j), V(x1, H, z0 + j), V(x1, H, z0 + j + 1), st.wallSide);
        if (winE)
            tq(T, Rectangle{84, 19, 8, 9}, V(x1 + 0.012f, wy0, z0 + j + 0.71f),
               V(x1 + 0.012f, wy0, z0 + j + 0.29f), V(x1 + 0.012f, wy1, z0 + j + 0.29f),
               V(x1 + 0.012f, wy1, z0 + j + 0.71f), WHT);
        tq(T, art::cell(st.wallCell), V(x0, 0, z0 + j), V(x0, 0, z0 + j + 1), V(x0, H, z0 + j + 1), V(x0, H, z0 + j), st.wallSide);
        if (winW)
            tq(T, Rectangle{84, 19, 8, 9}, V(x0 - 0.012f, wy0, z0 + j + 0.29f),
               V(x0 - 0.012f, wy0, z0 + j + 0.71f), V(x0 - 0.012f, wy1, z0 + j + 0.71f),
               V(x0 - 0.012f, wy1, z0 + j + 0.29f), WHT);
    }
    float doorX = x0 + o.w / 2 + 0.5f;
    drawBox(art::TX_PLANK, doorX - 0.52f, 0, z1 - 0.10f, doorX - 0.38f, 1.78f, z1 + 0.02f,
            WHT, st.trim, st.trim);
    drawBox(art::TX_PLANK, doorX + 0.38f, 0, z1 - 0.10f, doorX + 0.52f, 1.78f, z1 + 0.02f,
            WHT, st.trim, st.trim);
    if (o.hp > 0) {
        DrawCubeV(V(doorX, 0.84f, z1 + 0.015f), V(0.72f, 1.68f, 0.10f), st.door);
        DrawCubeV(V(doorX + 0.23f, 0.84f, z1 + 0.075f), V(0.045f, 0.045f, 0.025f), Color{245, 196, 74, 255});
    } else if (o.hp < 0) {
        DrawCubeV(V(doorX - 0.34f, 0.84f, z1 - 0.36f), V(0.10f, 1.68f, 0.76f), st.door);
    }
    if (st.porch) {  // portico su alcune case
        DrawCubeV(V(doorX - 0.62f, 0.80f, z1 + 0.58f), V(0.10f, 1.60f, 0.10f), st.trim);
        DrawCubeV(V(doorX + 0.62f, 0.80f, z1 + 0.58f), V(0.10f, 1.60f, 0.10f), st.trim);
        drawBox(st.roofCell, doorX - 0.80f, 1.60f, z1 - 0.02f, doorX + 0.80f, 1.72f, z1 + 0.72f,
                st.roof, st.roof, st.roofBack);
    }
    tq(T, art::cell(st.wallCell), V(x1, H, z1), V(x1, H, z0), V(x1, H + R, zm), V(x1, H + R, zm), st.wallSide);
    tq(T, art::cell(st.wallCell), V(x0, H, z0), V(x0, H, z1), V(x0, H + R, zm), V(x0, H + R, zm), st.wallSide);
    float eF = z1 + 0.35f, eB = z0 - 0.35f;
    auto slope = [&](int i, float zE, float zR, int tx, Color c) {
        for (int r = 0; r < 2; r++) {
            float t0 = r / 2.f, t1 = (r + 1) / 2.f;
            float za = zE + (zR - zE) * t0, ya = (H - 0.1f) + (H + R - (H - 0.1f)) * t0;
            float zb = zE + (zR - zE) * t1, yb = (H - 0.1f) + (H + R - (H - 0.1f)) * t1;
            tq(T, art::cell(tx), V(x0 + i, ya, za), V(x0 + i + 1, ya, za), V(x0 + i + 1, yb, zb), V(x0 + i, yb, zb), c);
        }
    };
    for (int i = 0; i < o.w; i++) { slope(i, eF, zm, st.roofCell, st.roof); slope(i, eB, zm, st.roofCell, st.roofBack); }
    if (st.chimney) {
        float cx = x0 + o.w * st.chimneyX;
        drawBox(art::TX_CHIM, cx - 0.32f, H + R * 0.3f, zm - 0.32f, cx + 0.32f, H + R + 0.52f, zm + 0.32f, WHT, st.wall, st.wallSide);
    }
}

static int terrainCell(int x, int y, float tm) {
    if (!W.inb(x, y)) return art::TX_W0 + (((int)(tm * 1.5f) + ((x + y) & 1)) & 1);
    int v = (int)(hash32((uint32_t)(x * 73856093) ^ (uint32_t)(y * 19349663)) & 3);
    switch (W.tile[y * MAPW + x]) {
        case T_GRASS: return art::TX_G0 + v;
        case T_DIRT: return art::TX_D0 + (v & 1);
        case T_SAND: return art::TX_S0 + (v & 1);
        case T_WATER: return art::TX_W0 + (((int)(tm * 1.5f) + ((x + y) & 1)) & 1);
        default: return art::TX_C0 + (v & 1);
    }
}

static void drawCharSprite(Texture2D sh, float x, float z, float aim, bool moving,
                           float anim, float scale, Color tint) {
    // Le tre direzioni dello sheet sono relative alla camera, non agli assi del mondo.
    // In questo modo il personaggio non mostra il fianco/retro sbagliato quando si orbita.
    float rel = remainderf(aim - camYaw, PI2);
    float side = sinf(rel), facing = cosf(rel);
    int row = 2; // profilo
    bool flip = side < 0.f;
    if (fabsf(facing) >= fabsf(side)) {
        row = facing >= 0.f ? 1 : 0; // retro se guarda in avanti, fronte se guarda la camera
        flip = false;
    }
    int frame = moving ? 1 + ((int)(anim * 7.f) & 1) : 0;
    // Un piccolo sollevamento evita z-fighting con il terreno.
    spriteQ(sh, Rectangle{(float)(frame * 16), (float)(row * 24), 16, 24},
            x, z, 0.92f * scale, 1.38f * scale, flip, tint, 0.035f);
}


// Cassa di provviste come vero cubo 3D (prima era uno sprite piatto marrone,
// quasi identico a muri e barricate): legno chiaro, banda gialla, croce
// rossa sul coperchio e montanti scuri. Si riconosce da ogni angolazione.
static void drawCrate(const Obj& o, bool highlighted, float tm) {
    float x0 = o.x + 0.08f, x1 = o.x + 0.92f, z0 = o.y + 0.08f, z1 = o.y + 0.92f;
    drawBox(art::TX_PLANK, x0, 0, z0, x1, 0.70f, z1,
            Color{255, 216, 160, 255}, Color{255, 196, 132, 255}, Color{232, 168, 108, 255});
    drawBox(art::TX_PLANK, x0 - 0.04f, 0.70f, z0 - 0.04f, x1 + 0.04f, 0.82f, z1 + 0.04f,
            Color{255, 226, 176, 255}, Color{206, 150, 92, 255}, Color{186, 130, 80, 255});
    Color band{250, 210, 60, 255}, post{70, 52, 40, 255}, cross{214, 52, 60, 255};
    // banda gialla su tutti i lati
    DrawCubeV(V(o.x + 0.5f, 0.40f, z1 + 0.015f), V(0.86f, 0.14f, 0.03f), band);
    DrawCubeV(V(o.x + 0.5f, 0.40f, z0 - 0.015f), V(0.86f, 0.14f, 0.03f), band);
    DrawCubeV(V(x1 + 0.015f, 0.40f, o.y + 0.5f), V(0.03f, 0.14f, 0.86f), band);
    DrawCubeV(V(x0 - 0.015f, 0.40f, o.y + 0.5f), V(0.03f, 0.14f, 0.86f), band);
    // montanti agli angoli
    for (int i = 0; i < 2; i++) for (int j = 0; j < 2; j++)
        DrawCubeV(V(i ? x1 - 0.04f : x0 + 0.04f, 0.41f, j ? z1 - 0.04f : z0 + 0.04f),
                  V(0.09f, 0.82f, 0.09f), post);
    // croce rossa sul coperchio
    DrawCubeV(V(o.x + 0.5f, 0.835f, o.y + 0.5f), V(0.56f, 0.03f, 0.17f), cross);
    DrawCubeV(V(o.x + 0.5f, 0.835f, o.y + 0.5f), V(0.17f, 0.03f, 0.56f), cross);
    if (highlighted) {
        // Cornice luminosa pulsante a terra: e' la cassa che aprirai con E.
        unsigned char a = (unsigned char)(170 + 70 * sinf(tm * 6.f));
        Color glow{255, 230, 90, a};
        float e = 0.03f;
        DrawCubeV(V(o.x + 0.5f, 0.035f, o.y - e), V(1.14f, 0.05f, 0.07f), glow);
        DrawCubeV(V(o.x + 0.5f, 0.035f, o.y + 1.f + e), V(1.14f, 0.05f, 0.07f), glow);
        DrawCubeV(V(o.x - e, 0.035f, o.y + 0.5f), V(0.07f, 0.05f, 1.14f), glow);
        DrawCubeV(V(o.x + 1.f + e, 0.035f, o.y + 0.5f), V(0.07f, 0.05f, 1.14f), glow);
    }
}

// Billboard ruotato nel piano dello schermo (per l'oggetto in mano).
static void spriteQRot(Texture2D t, Rectangle s, float x, float z, float w, float h,
                       float lift, float angle, Color c) {
    const float e = 0.02f;
    float u0 = (s.x + e) / t.width, u1 = (s.x + s.width - e) / t.width;
    float v0 = (s.y + e) / t.height, v1 = (s.y + s.height - e) / t.height;
    float ca = cosf(angle), sa = sinf(angle);
    float cy = lift + h * 0.5f;
    auto corner = [&](float dx, float dy) {
        float rx = dx * ca - dy * sa, ry = dx * sa + dy * ca;
        return V(x + gRightX * rx, cy + ry, z + gRightZ * rx);
    };
    texQuad(t, u0, v0, u1, v1, corner(-w/2, -h/2), corner(w/2, -h/2),
            corner(w/2, h/2), corner(-w/2, h/2), c);
}
// Oggetto tenuto in mano, visibile accanto al personaggio (ascia compresa):
// oscilla camminando e ruota durante l'attacco.
static void drawHeldItem(const PlayerS& p, float scale, float tm) {
    int item = p.id == myId ? p.inv[p.sel].item : p.held;
    if (!item || p.inCar != -1) return;
    float size = (item == I_AXE || item == I_SPEAR || item == I_RIFLE || item == I_SHOTGUN) ? 0.64f
               : (item == I_BAT || item == I_PISTOL) ? 0.52f : 0.40f;
    size *= scale;
    float bob = p.moving ? 0.03f * sinf(p.anim * 11.f) : 0.f;
    float angle = -0.32f;
    if (p.atk) angle += 0.85f * sinf(tm * 17.f);
    // Spostato verso la camera rispetto al piano del personaggio: sullo
    // stesso piano i due billboard si contendevano la profondita' pixel a
    // pixel (z-fighting) e l'oggetto flickerava. La camera sta a
    // target - forward*distanza, quindi "verso la camera" e' -forward:
    // col segno opposto l'oggetto finiva dietro il personaggio, invisibile.
    float fx = cosf(camYaw), fz = sinf(camYaw);
    float hx = p.rx + gRightX * 0.36f * scale - fx * 0.12f;
    float hz = p.rz + gRightZ * 0.36f * scale - fz * 0.12f;
    rlDisableDepthMask();
    spriteQRot(AS.icons, Rectangle{(float)(item * 10), 0, 10, 10}, hx, hz,
               size, size, 0.40f * scale + bob, angle, WHT);
    rlEnableDepthMask();
}
// Auto 3D a blocchi, orientata secondo l'angolo di guida.
static void drawCar(const Car& c) {
    static const Color cols[6] = {{198,52,52,255},{52,96,198,255},{240,180,44,255},
                                  {64,168,96,255},{232,232,238,255},{140,84,196,255}};
    Color body = cols[c.color % 6];
    float wear = 1.f - 0.45f * (1.f - clampf(c.hp, 0.f, 100.f) / 100.f);
    body = Color{(unsigned char)(body.r * wear), (unsigned char)(body.g * wear),
                 (unsigned char)(body.b * wear), 255};
    Color dark{(unsigned char)(body.r * 0.72f), (unsigned char)(body.g * 0.72f),
               (unsigned char)(body.b * 0.72f), 255};
    rlPushMatrix();
    rlTranslatef(c.x, 0, c.z);
    rlRotatef(-c.angle * 57.29578f, 0, 1, 0);
    DrawCubeV(V(0, 0.16f, 0), V(1.86f, 0.14f, 0.94f), Color{34, 34, 40, 255});       // sottoscocca
    DrawCubeV(V(0, 0.42f, 0), V(1.92f, 0.40f, 0.92f), body);                          // carrozzeria
    DrawCubeV(V(0.62f, 0.60f, 0), V(0.62f, 0.10f, 0.86f), dark);                      // cofano
    DrawCubeV(V(-0.14f, 0.82f, 0), V(0.98f, 0.44f, 0.84f), Color{38, 54, 78, 255});   // abitacolo/vetri
    DrawCubeV(V(-0.14f, 1.07f, 0), V(1.02f, 0.08f, 0.88f), dark);                     // tetto
    DrawCubeV(V(0.97f, 0.34f, 0), V(0.08f, 0.20f, 0.96f), Color{70, 70, 78, 255});    // paraurti ant.
    DrawCubeV(V(-0.97f, 0.34f, 0), V(0.08f, 0.20f, 0.96f), Color{70, 70, 78, 255});   // paraurti post.
    DrawCubeV(V(0.97f, 0.50f, 0.30f), V(0.05f, 0.13f, 0.20f), Color{255, 240, 170, 255});
    DrawCubeV(V(0.97f, 0.50f, -0.30f), V(0.05f, 0.13f, 0.20f), Color{255, 240, 170, 255});
    DrawCubeV(V(-0.97f, 0.50f, 0.30f), V(0.05f, 0.13f, 0.20f), Color{220, 40, 40, 255});
    DrawCubeV(V(-0.97f, 0.50f, -0.30f), V(0.05f, 0.13f, 0.20f), Color{220, 40, 40, 255});
    for (int i = 0; i < 4; i++) {
        float wx = (i < 2 ? 0.62f : -0.62f), wz = (i % 2 ? 0.47f : -0.47f);
        rlPushMatrix();
        rlTranslatef(wx, 0.21f, wz);
        rlRotatef(90.f, 1, 0, 0);
        DrawCylinder(V(0, 0, 0), 0.21f, 0.21f, 0.16f, 10, Color{24, 24, 28, 255});
        DrawCylinder(V(0, 0, 0), 0.09f, 0.09f, 0.18f, 8, Color{170, 170, 180, 255});
        rlPopMatrix();
    }
    rlPopMatrix();
}

static void drawWorld3D(float cx, float cz, float tm) {
    int ix = (int)floorf(cx), iz = (int)floorf(cz);
    Texture2D T = AS.terrain;
    for (int z = iz - 16; z <= iz + 9; z++)
        for (int x = ix - 20; x <= ix + 20; x++)
            tq(T, art::cell(terrainCell(x, z, tm)), V((float)x, 0, z + 1.f), V(x + 1.f, 0, z + 1.f), V(x + 1.f, 0, (float)z), V((float)x, 0, (float)z), WHT);
    if (stampv.size() < W.objs.size() + 64) stampv.resize(W.objs.size() + 64, 0);
    sprites.clear();
    int hlCrate = -1;
    if (scene == S_GAME && P[myId].used) {
        InteractTarget tgt = interactTarget(P[myId]);
        if (tgt.kind == IK_CRATE) hlCrate = tgt.id;
    }
    for (int z = iz - 16; z <= iz + 9; z++)
        for (int x = ix - 20; x <= ix + 20; x++) {
            int o = W.objAt(x, z);
            if (o < 0 || stampv[o] == frameNo) continue;
            stampv[o] = frameNo;
            const Obj& ob = W.objs[o];
            if (ob.type == O_CRATE) drawCrate(ob, o == hlCrate, tm);
            else if (ob.type == O_HOUSE) drawHouse(ob, o);
            else if (ob.type == O_WALL)
                drawBox(art::TX_PLANK, ob.x + 0.05f, 0, ob.y + 0.05f, ob.x + 0.95f, 0.95f, ob.y + 0.95f,
                        Color{255, 255, 255, 255}, Color{235, 235, 235, 255}, Color{190, 190, 190, 255});
            else {
                float sx = ob.x + 0.5f, sz = ob.y + 0.85f;
                sprites.push_back({spriteViewDepth(sx, 0.85f, sz), 0, (void*)&W.objs[o]});
            }
        }
    for (auto& kv : CARS) {
        const Car& c = kv.second;
        if (hypotf(c.x - cx, c.z - cz) >= 30.f) continue;
        drawCar(c);
        // Fumo dal cofano quando l'auto e' malconcia (piu' fitto da distrutta).
        if (c.hp < 40.f && (frameNo + c.id * 7) % (c.hp <= 0 ? 4 : 9) == 0)
            spawnPart(c.x + cosf(c.angle) * 0.6f, 0.85f, c.z + sinf(c.angle) * 0.6f,
                      rf(-0.15f, 0.15f), rf(0.7f, 1.1f), rf(-0.15f, 0.15f),
                      rf(0.8f, 1.4f), Color{60, 60, 66, 200}, rf(0.16f, 0.26f));
    }
    for (auto& p : P) if (p.used && p.alive && p.st == 2 && p.inCar == -1)
        sprites.push_back({spriteViewDepth(p.rx, 0.75f, p.rz), 1, &p});
    for (auto& kv : Z)
        sprites.push_back({spriteViewDepth(kv.second.x, 0.75f, kv.second.z), 2, &kv.second});
    for (auto& kv : D)
        sprites.push_back({spriteViewDepth(kv.second.x, 0.25f, kv.second.z), 3, &kv.second});
    // Le trasparenze alpha dei billboard vengono disegnate dal piu' lontano al piu' vicino.
    std::sort(sprites.begin(), sprites.end(), [](const SE& a, const SE& b) { return a.depth > b.depth; });

    rlDisableDepthMask();
    for (auto& s : sprites) {
        if (s.kind == 0) {
            const Obj& o = *(Obj*)s.ptr;
            if (o.type == O_TREE) shadowAt(o.x + 0.5f, o.y + 0.85f, 1.5f);
            else if (o.type == O_ROCK) shadowAt(o.x + 0.5f, o.y + 0.85f, 1.1f);
        } else if (s.kind == 1) { PlayerS* p = (PlayerS*)s.ptr; shadowAt(p->rx, p->rz, 0.9f); }
        else if (s.kind == 2) { Zombie* z = (Zombie*)s.ptr; shadowAt(z->x, z->z, z->kind == 2 ? 1.3f : 0.9f); }
    }
    rlEnableDepthMask();

    for (auto& s : sprites) {
        if (s.kind == 0) {
            const Obj& o = *(Obj*)s.ptr;
            float x = o.x + 0.5f;
            switch (o.type) {
                case O_TREE: spriteQ(AS.objs, AS.tree, x, o.y + 0.85f, 1.5f, 2.0f, false, WHT); break;
                case O_ROCK: spriteQ(AS.objs, AS.rock, x, o.y + 0.9f, 1.0f, 0.75f, false, WHT); break;
                case O_BUSH: spriteQ(AS.objs, o.state ? AS.bushB : AS.bush, x, o.y + 0.9f, 1.0f, 0.875f, false, WHT); break;
                case O_FIRE: spriteQ(AS.objs, ((int)(tm * 6) & 1) ? AS.fire1 : AS.fire0, x, o.y + 0.8f, 0.8f, 1.05f, false, WHT); break;
            }
        } else if (s.kind == 1) {
            PlayerS* p = (PlayerS*)s.ptr;
            Color tint = p->hurt > 0 ? Color{255, 130, 130, 255} : WHT;
            // Dentro casa il personaggio e' un po' piu' piccolo: con la
            // camera ravvicinata prima riempiva quasi tutta la stanza.
            float scale = 1.0f;
            if (p->id == myId) scale = 1.0f - 0.18f * camIndoorBlend;
            else for (const Obj& h : W.objs)
                if (pointInsideHouse(p->rx, p->rz, h)) { scale = 0.82f; break; }
            drawCharSprite(sheetOf(*p), p->rx, p->rz, p->aim, p->moving, p->anim, scale, tint);
            drawHeldItem(*p, scale, tm);
        } else if (s.kind == 2) {
            Zombie* z = (Zombie*)s.ptr;
            Color tint = z->hurt > 0 ? Color{255, 140, 140, 255} : WHT;
            float scale = z->kind == 2 ? 1.35f : (z->kind == 1 ? 0.95f : 1.0f);
            for (const Obj& h : W.objs)
                if (pointInsideHouse(z->x, z->z, h)) { scale *= 0.85f; break; }
            drawCharSprite(AS.zsheet[z->kind], z->x, z->z, z->aim, z->moving, z->anim, scale, tint);
        } else {
            Drop* d = (Drop*)s.ptr;
            float bob = 0.15f + 0.05f * sinf(tm * 4 + d->id);
            spriteQ(AS.icons, Rectangle{(float)(d->item * 10), 0, 10, 10}, d->x, d->z, 0.55f, 0.55f, false, WHT, bob);
        }
    }
    for (auto& p : parts) {
        float f = clampf(p.life / p.max, 0, 1);
        Color c = p.c;
        c.a = (unsigned char)(255 * f);
        spriteQ(AS.objs, AS.white, p.x, p.z, p.s, p.s, false, c, p.y);
    }
    for (auto& t : tracers) DrawLine3D(V(t.x1, 0.7f, t.z1), V(t.x2, 0.7f, t.z2), Color{255, 240, 160, 255});
}

// Disegna il mondo in rtScene e le luci notturne in rtDark.
static void renderWorld(float cx, float cz, float tm, float dt = 0.f) {
    setupCamera(cx, cz, dt);
    frameNo++;
    float L = dayLight(tod);
    BeginTextureMode(rtScene);
    ClearBackground(Color{26, 52, 110, 255});
    rlSetClipPlanes(0.08, 140.0);
    BeginMode3D(cam);
    rlDisableBackfaceCulling();
    drawWorld3D(cx, cz, tm);
    EndMode3D();
    rlEnableBackfaceCulling();
    EndTextureMode();

    float A = (1.f - L) * 0.80f;
    BeginTextureMode(rtDark);
    ClearBackground(Color{(unsigned char)(8 * A), (unsigned char)(10 * A), (unsigned char)(34 * A), (unsigned char)(255 * A)});
    if (A > 0.02f) {
        Vector2 a = GetWorldToScreenEx(V(cx, 0, cz), cam, RW, RH), b = GetWorldToScreenEx(V(cx + 1, 0, cz), cam, RW, RH);
        float ppt = fabsf(b.x - a.x);
        auto light = [&](float x, float z, float rad) {
            Vector2 s = GetWorldToScreenEx(V(x, 0.3f, z), cam, RW, RH);
            float r = rad * ppt;
            DrawTexturePro(AS.light, Rectangle{0, 0, 64, 64}, Rectangle{s.x - r, s.y - r, r * 2, r * 2}, Vector2{0, 0}, 0, WHT);
        };
        rlSetBlendFactors(RL_ZERO, RL_ONE_MINUS_SRC_ALPHA, RL_FUNC_ADD);
        BeginBlendMode(BLEND_CUSTOM);
        for (auto& p : P) if (p.used && p.st == 2 && p.alive) light(p.rx, p.rz, 5.5f);
        for (int fid : W.fires) {
            const Obj& f = W.objs[fid];
            light(f.x + 0.5f, f.y + 0.5f, 7.f + 0.4f * sinf(tm * 9 + fid));
        }
        EndBlendMode();
    }
    EndTextureMode();
}

static void compositeWorld() {
    float A = (1.f - dayLight(tod)) * 0.80f;
    DrawTexturePro(rtScene.texture, Rectangle{0, 0, (float)RW, -(float)RH}, Rectangle{0, 0, (float)RW, (float)RH}, Vector2{0, 0}, 0, WHT);
    if (A > 0.02f) {
        BeginBlendMode(BLEND_ALPHA_PREMULTIPLY);
        DrawTexturePro(rtDark.texture, Rectangle{0, 0, (float)RW, -(float)RH}, Rectangle{0, 0, (float)RW, (float)RH}, Vector2{0, 0}, 0, WHT);
        EndBlendMode();
    }
}

// ------------------------------------------------------------ UI helper
static void txt(const string& s, int x, int y, int sz, Color c) {
    DrawText(s.c_str(), x + 1, y + 1, sz, Color{0, 0, 0, 200});
    DrawText(s.c_str(), x, y, sz, c);
}
static void txtC(const string& s, int cx, int y, int sz, Color c) { txt(s, cx - MeasureText(s.c_str(), sz) / 2, y, sz, c); }
static void drawIcon(int item, int x, int y, int sc) {
    DrawTexturePro(AS.icons, Rectangle{(float)(item * 10), 0, 10, 10}, Rectangle{(float)x, (float)y, (float)(10 * sc), (float)(10 * sc)}, Vector2{0, 0}, 0, WHT);
}
static void bar(int x, int y, int w, int h, float v, float mx, Color c, const char* label) {
    DrawRectangle(x - 1, y - 1, w + 2, h + 2, Color{0, 0, 0, 200});
    DrawRectangle(x, y, w, h, Color{50, 40, 50, 255});
    DrawRectangle(x, y, (int)(w * clampf(v / mx, 0, 1)), h, c);
    if (label) txt(label, x + 2, y + (h - 10) / 2, 10, WHT);
}
static void panel(Rectangle r) {
    DrawRectangleRounded(Rectangle{r.x + 2, r.y + 3, r.width, r.height}, 0.06f, 6, Color{0, 0, 0, 160});
    DrawRectangleRounded(r, 0.06f, 6, Color{22, 18, 44, 232});
    DrawRectangleRoundedLines(r, 0.06f, 6, Color{150, 128, 214, 255});
    DrawRectangleRoundedLines(Rectangle{r.x + 3, r.y + 3, r.width - 6, r.height - 6}, 0.06f, 6,
                              Color{86, 70, 140, 160});
}
static bool uiButton(Rectangle r, const char* label, bool enabled = true) {
    bool h = enabled && hover(r);
    DrawRectangleRounded(r, 0.25f, 6, h ? Color{104, 78, 168, 255}
                                        : enabled ? Color{52, 42, 96, 255} : Color{40, 38, 56, 255});
    DrawRectangleRoundedLines(r, 0.25f, 6, h ? Color{255, 220, 110, 255} : Color{130, 112, 190, 255});
    txtC(label, (int)(r.x + r.width / 2), (int)(r.y + (r.height - 10) / 2), 10,
         enabled ? WHT : Color{130, 130, 150, 255});
    return h && mClick;
}

// ------------------------------------------------------------ overlay su entita' (nomi, barre vita)
static void drawOverlay() {
    for (auto& p : P) {
        if (!p.used || p.st != 2 || !p.alive) continue;
        Vector2 s = GetWorldToScreenEx(V(p.rx, p.inCar != -1 ? 1.55f : 1.1f, p.rz), cam, RW, RH);
        txtC(p.name, (int)s.x, (int)s.y - 22, 10, p.id == myId ? Color{255, 240, 140, 255} : Color{190, 240, 255, 255});
    }
    // Marcatore giallo rimbalzante sopra le casse vicine: si capisce subito
    // quali oggetti sono casse di provviste e dove andare per aprirle.
    if (scene == S_GAME && P[myId].used && P[myId].alive) {
        float bob = 2.5f * sinf((float)GetTime() * 4.f);
        for (const Obj& o : W.objs) {
            if (o.type != O_CRATE) continue;
            float cx = o.x + 0.5f, cz = o.y + 0.5f;
            if (hypotf(cx - P[myId].rx, cz - P[myId].rz) > 7.5f) continue;
            if (spriteViewDepth(cx, 1.2f, cz) <= 0.f) continue;
            Vector2 sp = GetWorldToScreenEx(V(cx, 1.25f, cz), cam, RW, RH);
            if (sp.x < 6 || sp.x > RW - 6 || sp.y < 10 || sp.y > RH - 6) continue;
            DrawRectanglePro(Rectangle{sp.x, sp.y + bob, 7, 7}, Vector2{3.5f, 3.5f}, 45.f,
                             Color{250, 210, 60, 255});
            DrawRectanglePro(Rectangle{sp.x, sp.y + bob, 3, 3}, Vector2{1.5f, 1.5f}, 45.f,
                             Color{214, 52, 60, 255});
        }
    }
    // Barra della resistenza sopra le auto vicine (o quella che guidi).
    if (scene == S_GAME && P[myId].used) {
        for (auto& kv : CARS) {
            const Car& c = kv.second;
            bool mine = c.driver == myId;
            if (!mine && hypotf(c.x - P[myId].rx, c.z - P[myId].rz) > 10.f) continue;
            if (spriteViewDepth(c.x, 1.3f, c.z) <= 0.f) continue;
            Vector2 sp = GetWorldToScreenEx(V(c.x, 1.45f, c.z), cam, RW, RH);
            if (sp.x < 26 || sp.x > RW - 26 || sp.y < 12 || sp.y > RH - 8) continue;
            Color hc = c.hp > 55 ? Color{80, 205, 95, 255}
                     : c.hp > 28 ? Color{240, 180, 50, 255} : Color{225, 55, 45, 255};
            bar((int)sp.x - 24, (int)sp.y - 8, 48, 6, c.hp, 100, hc, nullptr);
            txtC(c.hp <= 0 ? "DISTRUTTA" : "AUTO " + std::to_string((int)c.hp),
                 (int)sp.x, (int)sp.y - 19, 9, hc);
        }
    }
    for (auto& kv : Z) {
        const Zombie& z = kv.second;
        if (z.hp >= z.maxhp - 0.5f) continue;
        Vector2 s = GetWorldToScreenEx(V(z.x, 1.1f, z.z), cam, RW, RH);
        bar((int)s.x - 8, (int)s.y - 14, 16, 3, z.hp, z.maxhp, Color{220, 50, 50, 255}, nullptr);
    }
}

// ------------------------------------------------------------ HUD
static void drawHud() {
    PlayerS& me = P[myId];
    // barre
    bar(6, 236, 96, 10, me.hp, 100, Color{200, 40, 50, 255}, "VITA");
    bar(6, 248, 96, 10, me.hunger, 100, Color{230, 140, 40, 255}, "FAME");
    bar(6, 260, 96, 6, me.stam, 100, Color{90, 200, 90, 255}, nullptr);
    // giorno e ora
    float hour = fmodf(6.f + tod * 24.f, 24.f);
    char buf[64];
    snprintf(buf, sizeof buf, "Giorno %d   %02d:%02d", day, (int)hour, (int)((hour - (int)hour) * 60));
    txtC(buf, RW / 2, 4, 10, dayLight(tod) < 0.4f ? Color{150, 170, 255, 255} : Color{255, 240, 160, 255});
    // giocatori
    int y = 6;
    for (auto& p : P) {
        if (!p.used || p.st != 2) continue;
        txt(p.name, 6, y, 10, p.alive ? WHT : Color{150, 150, 150, 255});
        bar(70, y + 2, 40, 6, p.alive ? p.hp : 0, 100, Color{200, 40, 50, 255}, nullptr);
        y += 12;
    }
    // minimappa
    {
        float sx = clampf(me.rx - 40, 0, MAPW - 80), sy = clampf(me.rz - 40, 0, MAPH - 80);
        Rectangle dst{(float)RW - 86, 6, 80, 80};
        DrawRectangle((int)dst.x - 2, (int)dst.y - 2, 84, 84, Color{0, 0, 0, 200});
        DrawTexturePro(W.mini, Rectangle{sx, sy, 80, 80}, dst, Vector2{0, 0}, 0, WHT);
        for (auto& p : P) {
            if (!p.used || p.st != 2 || !p.alive) continue;
            float px = dst.x + (p.rx - sx), py = dst.y + (p.rz - sy);
            if (px >= dst.x && py >= dst.y && px < dst.x + 80 && py < dst.y + 80)
                DrawRectangle((int)px - 1, (int)py - 1, 3, 3, p.id == myId ? Color{255, 255, 80, 255} : Color{80, 240, 255, 255});
        }
        for (const Obj& o : W.objs) {
            if (o.type != O_CRATE) continue;
            float px = dst.x + (o.x + 0.5f - sx), py = dst.y + (o.y + 0.5f - sy);
            if (px >= dst.x && py >= dst.y && px < dst.x + 80 && py < dst.y + 80)
                DrawRectangle((int)px - 1, (int)py - 1, 3, 3, Color{250, 210, 60, 255});
        }
        for (auto& kv : CARS) {
            float px = dst.x + (kv.second.x - sx), py = dst.y + (kv.second.z - sy);
            if (px >= dst.x && py >= dst.y && px < dst.x + 80 && py < dst.y + 80)
                DrawRectangle((int)px - 2, (int)py - 1, 4, 3, Color{120, 230, 255, 255});
        }
        float fx = dst.x + (W.spawnX - sx), fy = dst.y + (W.spawnZ - sy);
        if (fx >= dst.x && fy >= dst.y && fx < dst.x + 80 && fy < dst.y + 80) DrawRectangle((int)fx, (int)fy - 2, 2, 4, Color{255, 60, 60, 255});
    }
    // inventario 2 righe da 8
    for (int i = 0; i < INV_SLOTS; i++) {
        Rectangle r{(float)(RW / 2 - 88 + (i % 8) * 22), (float)(RH - 46 + (i / 8) * 22), 21, 21};
        DrawRectangleRec(r, i == me.sel ? Color{90, 70, 30, 235} : Color{20, 16, 40, 215});
        DrawRectangleLines((int)r.x, (int)r.y, 21, 21, i == me.sel ? Color{255, 220, 80, 255} : Color{90, 80, 130, 255});
        const Slot& s = me.inv[i];
        if (s.item) {
            drawIcon(s.item, (int)r.x + 5, (int)r.y + 5, 1);
            if (s.n > 1) txt(std::to_string(s.n), (int)r.x + 2, (int)r.y + 11, 10, WHT);
        }
        if (i < 8) txt(std::to_string(i + 1), (int)r.x + 1, (int)r.y, 10, Color{160, 160, 200, 255});
        if (mClick && hover(r) && me.alive) me.sel = i;
    }
    if (me.inv[me.sel].item) txtC(itemDef(me.inv[me.sel].item).name, RW / 2, RH - 58, 10, Color{255, 240, 160, 255});
    int ammo = invCount(me, I_AMMO);
    if (ammo) { drawIcon(I_AMMO, RW / 2 + 92, RH - 22, 1); txt(std::to_string(ammo), RW / 2 + 104, RH - 22, 10, WHT); }
    if (SET.showHints) {
        float doorDist = 0.f;
        int doorId = nearbyHouseDoor(me, 3.0f, &doorDist);
        if (doorId >= 0) {
            int durability = std::min(DOOR_MAX_DURABILITY, std::abs((int)W.objs[doorId].hp));
            string doorLine = "PORTA " + std::to_string(durability) + "/100";
            if (durability < DOOR_MAX_DURABILITY) doorLine += "   [R] ripara: 2 tronchi";
            txtC(doorLine, RW / 2, 20, 10, durability < 35 ? Color{255, 130, 100, 255} : Color{245, 220, 150, 255});
        }
        txtC("TAB inventario  |  C crafting  |  H guida  |  Fucile: tieni DX per mirare",
             RW / 2, 34, 8, Color{190, 200, 220, 220});
    }
    // Prompt di interazione: dice esattamente cosa fara' E adesso.
    if (me.alive && !chatOpen && !paused && !tutorialOpen && !craftOpen && !invOpen && crateUiId < 0) {
        InteractTarget tgt = interactTarget(me);
        const char* prompt = nullptr;
        string promptDyn;
        Color pc{255, 240, 170, 255};
        switch (tgt.kind) {
            case IK_CRATE: prompt = "[E] Apri la cassa"; break;
            case IK_BUSH: prompt = "[E] Raccogli bacche"; break;
            case IK_ENTER: prompt = "[E] Entra in casa"; break;
            case IK_EXIT: prompt = "[E] Esci dalla casa"; break;
            case IK_LOOT_HOUSE: prompt = "[E] Cerca provviste"; break;
            case IK_HOUSE_DONE: prompt = "Casa gia' saccheggiata"; pc = Color{190, 190, 200, 255}; break;
            case IK_CAR: {
                prompt = "[E] Guida l'auto";
                auto cit = CARS.find(tgt.id);
                if (cit != CARS.end() && cit->second.hp < 100.f && invCount(me, I_SCRAP) >= 2) {
                    promptDyn = "[E] Guida l'auto   [R] Ripara (2 rottami)";
                    prompt = promptDyn.c_str();
                }
                break;
            }
            case IK_CAR_BROKEN:
                prompt = invCount(me, I_SCRAP) >= 2 ? "Auto distrutta - [R] Ripara (2 rottami)"
                                                    : "Auto distrutta: servono 2 rottami (R)";
                pc = Color{255, 150, 120, 255};
                break;
            case IK_CAR_LOCKED: prompt = "Auto chiusa: servono le chiavi (nelle casse)"; pc = Color{255, 190, 130, 255}; break;
            case IK_EXIT_CAR: prompt = "[E] Scendi dall'auto"; break;
            default: break;
        }
        if (prompt) {
            int w = MeasureText(prompt, 11) + 16;
            DrawRectangle(RW / 2 - w / 2, RH - 86, w, 17, Color{10, 8, 24, 205});
            DrawRectangleLines(RW / 2 - w / 2, RH - 86, w, 17, Color{250, 210, 90, 255});
            txtC(prompt, RW / 2, RH - 83, 11, pc);
        }
    }

    // chat
    int cy = 222;
    for (int i = (int)chatLog.size() - 1; i >= 0 && cy > 130; i--) {
        if (chatLog[i].t <= 0 && !chatOpen) break;
        Color c = chatLog[i].c;
        c.a = (unsigned char)(chatOpen ? 255 : 255 * clampf(chatLog[i].t, 0, 1));
        txt(chatLog[i].s, 6, cy - 12, 10, c);
        cy -= 12;
    }
    if (chatOpen) {
        DrawRectangle(4, 226 - 2 - 0, 300, 12, Color{0, 0, 0, 200});
        txt("> " + chatBuf + (((int)(GetTime() * 2) & 1) ? "_" : ""), 6, 225, 10, WHT);
    }
    if (tpPromptT > 0) {
        DrawRectangle(RW / 2 - 130, 20, 260, 14, Color{20, 60, 90, 230});
        txtC("Richiesta teletrasporto:  [Y] accetta   [N] rifiuta", RW / 2, 22, 10, Color{150, 230, 255, 255});
    }
    // Pannello inventario (TAB/I): trascina per riordinare, click destro
    // lascia 1, pulsanti per lasciare 1 o tutto lo stack selezionato.
    if (invOpen && me.alive) {
        static int dragSlot = -1;
        Rectangle pr{RW / 2 - 150, 52, 300, 168};
        panel(pr);
        txtC("INVENTARIO", RW / 2, 60, 13, Color{255, 230, 140, 255});
        txtC("Trascina per riordinare - click destro: lascia 1", RW / 2, 76, 9, Color{180, 190, 220, 255});
        for (int i = 0; i < INV_SLOTS; i++) {
            Rectangle r{(float)(RW / 2 - 128 + (i % 8) * 32), (float)(92 + (i / 8) * 32), 30, 30};
            bool h = hover(r);
            DrawRectangleRounded(r, 0.18f, 4, i == me.sel ? Color{96, 74, 32, 255}
                                              : h ? Color{58, 50, 104, 255} : Color{30, 26, 58, 255});
            DrawRectangleRoundedLines(r, 0.18f, 4, i == me.sel ? Color{255, 220, 80, 255} : Color{96, 84, 146, 255});
            const Slot& sl = me.inv[i];
            if (sl.item && dragSlot != i) {
                drawIcon(sl.item, (int)r.x + 5, (int)r.y + 5, 2);
                if (sl.n > 1) txt(std::to_string(sl.n), (int)r.x + 3, (int)r.y + 18, 10, WHT);
            }
            if (h && mClick) { me.sel = i; if (sl.item) dragSlot = i; }
            if (h && mClickR && sl.item) { me.sel = i; uiInvDrop(i, 1); }
            if (!mDown && dragSlot >= 0 && h && dragSlot != i) { uiInvSwap(dragSlot, i); me.sel = i; }
        }
        if (!mDown) dragSlot = -1;
        if (dragSlot >= 0 && me.inv[dragSlot].item)
            drawIcon(me.inv[dragSlot].item, (int)mouseR.x - 10, (int)mouseR.y - 10, 2);
        string selName = me.inv[me.sel].item
            ? string(itemDef(me.inv[me.sel].item).name) + " x" + std::to_string(me.inv[me.sel].n)
            : "Slot vuoto";
        txtC(selName, RW / 2, 160, 11, Color{255, 240, 170, 255});
        bool has = me.inv[me.sel].item != 0;
        if (uiButton(Rectangle{RW / 2 - 128, 178, 80, 20}, "Lascia 1", has)) uiInvDrop(me.sel, 1);
        if (uiButton(Rectangle{RW / 2 - 40, 178, 88, 20}, "Lascia tutto", has)) uiInvDrop(me.sel, 0);
        if (uiButton(Rectangle{RW / 2 + 56, 178, 72, 20}, "Chiudi")) { invOpen = false; cameraMouseLock = true; }
        txtC("TAB/I o ESC per chiudere", RW / 2, 203, 9, Color{160, 170, 200, 255});
    }
    // Menu cassa: vedi il contenuto e scegli cosa prendere.
    if (crateUiId >= 0 && me.alive) {
        int rows = std::max(1, (int)crateUiSlots.size());
        float ph = 74 + rows * 24;
        Rectangle pr{RW / 2 - 140, (RH - ph) / 2, 280, ph};
        panel(pr);
        txtC("CASSA DI PROVVISTE", RW / 2, (int)pr.y + 8, 13, Color{255, 230, 140, 255});
        if (crateUiSlots.empty())
            txtC("Vuota", RW / 2, (int)pr.y + 34, 11, Color{190, 190, 210, 255});
        for (int i = 0; i < (int)crateUiSlots.size(); i++) {
            Rectangle row{pr.x + 12, pr.y + 30 + i * 24, 256, 22};
            DrawRectangleRounded(row, 0.22f, 4, hover(row) ? Color{58, 50, 104, 255} : Color{32, 28, 62, 255});
            drawIcon(crateUiSlots[i].item, (int)row.x + 4, (int)row.y + 1, 2);
            txt(string(itemDef(crateUiSlots[i].item).name) + "  x" + std::to_string(crateUiSlots[i].n),
                (int)row.x + 30, (int)row.y + 6, 11, WHT);
            if (uiButton(Rectangle{row.x + 196, row.y + 2, 54, 18}, "Prendi"))
                uiCrateAction(1, i);
        }
        float by = pr.y + ph - 34;
        if (uiButton(Rectangle{pr.x + 12, by, 120, 22}, "Prendi tutto", !crateUiSlots.empty()))
            uiCrateAction(2, -1);
        if (uiButton(Rectangle{pr.x + 148, by, 120, 22}, "Chiudi (E)"))
            uiCrateAction(0, -1);
    }
    // crafting
    if (craftOpen) {
        Rectangle pr{110, 30, 260, 190};
        panel(pr);
        txtC("CRAFTING - OGGETTI DI SOPRAVVIVENZA  (C per chiudere)", RW / 2, 36, 10, Color{255, 230, 140, 255});
        auto& R = recipes();
        for (int i = 0; i < (int)R.size(); i++) {
            Rectangle row{116, (float)(52 + i * 18), 248, 17};
            bool can = canCraft(me, R[i]);
            bool h = hover(row);
            DrawRectangleRec(row, h ? Color{70, 60, 120, 255} : Color{36, 30, 64, 255});
            drawIcon(R[i].out, (int)row.x + 3, (int)row.y + 3, 1);
            txt(string(itemDef(R[i].out).name) + (R[i].outN > 1 ? " x" + std::to_string(R[i].outN) : ""), (int)row.x + 17, (int)row.y + 3, 10, can ? Color{140, 255, 140, 255} : Color{200, 200, 200, 255});
            string req;
            for (int k = 0; k < 3; k++) if (R[i].in[k]) req += string(itemDef(R[i].in[k]).name) + " " + std::to_string(R[i].inN[k]) + "  ";
            txt(req, (int)row.x + 100, (int)row.y + 3, 10, can ? Color{210, 230, 210, 255} : Color{230, 130, 130, 255});
            if (mClick && h) {
                if (isHost) craftItem(me, i);
                else { net::W w; w.u8(M_CRAFT).u8(i); sendToHost(w.b); }
            }
        }
    }
    // morto
    if (!me.alive) {
        DrawRectangle(0, 90, RW, 50, Color{0, 0, 0, 170});
        txtC("SEI MORTO", RW / 2, 98, 20, Color{230, 60, 60, 255});
        txtC("Tornerai in vita all'alba del prossimo giorno (se un compagno sopravvive).", RW / 2, 124, 10, WHT);
    }
    // Tutorial interattivo facoltativo: H lo apre/chiude, frecce o pulsanti navigano.
    if (tutorialOpen) {
        const char* titles[6] = {"1. MOVIMENTO", "2. VISUALE", "3. ENTRARE NELLE CASE", "4. RACCOGLIERE RISORSE", "5. CRAFTING", "6. SOPRAVVIVENZA"};
        const char* a[6] = {
            "WASD muove il personaggio rispetto alla visuale. SHIFT fa correre",
            "Il mouse orienta la visuale. Il puntatore compare solo con TAB o mirando col Fucile (DX).",
            "Avvicinati alla porta e premi E. Dentro, E vicino alla porta ti fa uscire",
            "E vicino a una cassa apre il menu: scegli cosa prendere. Nelle casse ci sono anche le chiavi auto",
            "Premi C per aprire il crafting. Le ricette mostrano i materiali richiesti",
            "Controlla vita e fame. DX o F usa cibo, cure e oggetti piazzabili"
        };
        const char* b[6] = {
            "La direzione di movimento segue il puntamento del mouse.",
            "Premi E vicino a una casa o a un oggetto per interagire.",
            "Le porte hanno durabilita': gli zombie possono sfondarle. R usa 2 legni per riparare.",
            "TAB apre l'inventario: trascina gli oggetti, lasciali a terra a scelta. Le auto si guidano con E",
            "Puoi preparare cure, fuochi e strutture usando i materiali raccolti.",
            "Di notte i pericoli aumentano: prepara scorte e ripari prima del tramonto."
        };
        Rectangle r{46, 72, 388, 126};
        panel(r);
        txtC("GUIDA RAPIDA", RW / 2, 78, 12, Color{255, 230, 140, 255});
        txt(titles[tutorialStep], 60, 98, 11, Color{255, 240, 160, 255});
        txt(a[tutorialStep], 60, 119, 10, WHT);
        txt(b[tutorialStep], 60, 136, 10, Color{190, 210, 230, 255});
        txtC((std::to_string(tutorialStep + 1) + " / 6"), RW / 2, 158, 10, Color{170, 170, 200, 255});
        Rectangle prev{60, 174, 76, 17}, next{344, 174, 76, 17}, close{208, 174, 64, 17};
        auto tutButton = [&](Rectangle q, const char* label, bool active) {
            DrawRectangleRec(q, hover(q) ? Color{94, 72, 142, 255} : Color{48, 40, 82, 255});
            DrawRectangleLines((int)q.x, (int)q.y, (int)q.width, (int)q.height, Color{150, 130, 190, 255});
            txtC(label, (int)(q.x + q.width / 2), (int)q.y + 4, 9, active ? WHT : Color{130, 130, 150, 255});
            return mClick && hover(q);
        };
        if (tutButton(prev, "INDIETRO", tutorialStep > 0) && tutorialStep > 0) tutorialStep--;
        if (tutButton(next, tutorialStep == 5 ? "FINE" : "AVANTI", true)) {
            if (tutorialStep == 5) tutorialOpen = false; else tutorialStep++;
        }
        if (tutButton(close, "CHIUDI", true)) tutorialOpen = false;
    }
    // Puntatore: NIENTE mirino fisso al centro. Compare solo in due casi:
    // 1) mirando col Fucile (tasto destro tenuto premuto) -> mirino al centro;
    // 2) mouse libero con TAB (o menu aperti) -> segue il mouse per l'interfaccia.
    if (aimingRifle && me.alive && !paused && !tutorialOpen && !craftOpen && !chatOpen) {
        int cx = RW / 2, cy = RH / 2;
        Color cross{255, 244, 200, 235};
        DrawRectangle(cx - 7, cy, 5, 1, cross);
        DrawRectangle(cx + 3, cy, 5, 1, cross);
        DrawRectangle(cx, cy - 7, 1, 5, cross);
        DrawRectangle(cx, cy + 3, 1, 5, cross);
        DrawRectangle(cx, cy, 1, 1, Color{255, 210, 80, 255});
    } else if (!cursorCaptured) {
        int mx = (int)mouseR.x, my = (int)mouseR.y;
        DrawRectangle(mx - 4, my, 3, 1, WHT); DrawRectangle(mx + 2, my, 3, 1, WHT);
        DrawRectangle(mx, my - 4, 1, 3, WHT); DrawRectangle(mx, my + 2, 1, 3, WHT);
        DrawRectangle(mx, my, 1, 1, Color{255, 210, 80, 255});
    }
    // danno ricevuto
    if (me.hurt > 0) DrawRectangle(0, 0, RW, RH, Color{200, 0, 0, (unsigned char)(90 * clampf(me.hurt / 0.25f, 0, 1))});
}
