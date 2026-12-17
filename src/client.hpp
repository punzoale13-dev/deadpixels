#pragma once
// Rete lato client, input del giocatore locale e aggiornamento per-frame.
#include "host.hpp"
#include "rlgl.h"

static void toMenu(const string& msg);  // definita in menus.hpp
// Invio all'host: in modalita' relay il messaggio va in busta [7].
static void sendToHost(const vector<uint8_t>& b) {
    if (relayMode) {
        vector<uint8_t> m = {7};
        m.insert(m.end(), b.begin(), b.end());
        cpeer.send(m);
    } else cpeer.send(b);
}

// ------------------------------------------------------------ camera terza persona + mouse
static Camera3D cam;
static float gUy = 1.0f;
static float gRightX = 0.f, gRightZ = 1.f;
static float gUpX = 0.f, gUpZ = 0.f;
static float camX = 96, camZ = 96, camYaw = 0.f;
// Orbita indipendente dall'orientamento del personaggio, con limiti che
// evitano di guardare quasi verticalmente e perdere i billboard.
static float camPitch = 0.34f;
static constexpr float CAMERA_MOUSE_SENS = 0.00145f;
static bool cameraReady = false;
// Stato "morbido" della camera: distanza anti-muro, passaggio interno/esterno
// e zoom di mira vengono interpolati invece di saltare in un frame. I salti
// istantanei (soprattutto quando il raggio camera sfiora un angolo e la prima
// collisione cambia da un frame all'altro) erano la causa della vibrazione.
static float camDistSmooth = -1.f;   // distanza orizzontale effettiva
static float camIndoorBlend = 0.f;   // 0 fuori, 1 dentro una casa
static float camAimBlend = 0.f;      // 0 normale, 1 mirando col fucile
static bool aimingRifle = false;     // giocatore locale: DX premuto con il Fucile
static float smoothTowards(float cur, float target, float rate, float dt) {
    if (dt <= 0.f) return target;
    float k = 1.f - expf(-rate * dt);  // indipendente dal frame-rate
    return cur + (target - cur) * k;
}
static bool cursorCaptured = false;
static Vector2 mouseR{0, 0};
static bool mClick = false, mDown = false, mClickR = false;
// Tre modalita' del cursore. ATTENZIONE: in GLFW i modi NORMAL/HIDDEN/
// DISABLED si escludono a vicenda: chiamare HideCursor() mentre il cursore
// e' catturato (DisableCursor) annulla la cattura, il mouse esce dalla
// finestra e la visuale smette di ruotare. Era questo il bug: mai mischiare.
enum CursorMode { CM_CAPTURED, CM_FREE_HIDDEN, CM_OS };
static int cursorMode = -1;
static bool cursorForce = true;   // riapplica (avvio, fullscreen, focus)
static int mouseDeltaSkip = 0;    // frame da ignorare dopo la cattura
static void applyCursorMode(int mode) {
    if (mode == cursorMode && !cursorForce) return;
    cursorMode = mode;
    cursorForce = false;
    cursorCaptured = mode == CM_CAPTURED;
    if (mode == CM_CAPTURED) {
        DisableCursor();  // nascosto + posizione virtuale illimitata: mouse-look
        mouseDeltaSkip = 2;
        mouseR = Vector2{RW * 0.5f, RH * 0.5f};
        mClick = false;
    } else if (mode == CM_FREE_HIDDEN) {
        EnableCursor();
        HideCursor();     // si vede solo il puntatore disegnato dal gioco
    } else {
        EnableCursor();
        ShowCursor();     // menu: cursore di sistema
    }
}
static void setCursorCaptured(bool captured) {
    applyCursorMode(captured ? CM_CAPTURED : CM_FREE_HIDDEN);
}
// Applica le impostazioni che toccano la finestra (fullscreen, vsync).
static void applyWindowSettings() {
    // Schermo intero "borderless" alla risoluzione nativa del monitor.
    // ToggleFullscreen() invece cambia modalita' video alla risoluzione
    // della finestra (1440x810): su molti sistemi il risultato era una
    // finestra ingrandita con barra del titolo e taskbar ancora visibili.
    bool borderless = IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE);
    if (SET.fullscreen && !borderless) {
        if (IsWindowFullscreen()) ToggleFullscreen();
        ToggleBorderlessWindowed();  // senza bordi, dimensione = monitor
        SetWindowPosition(0, 0);
        SetWindowFocused();
    } else if (!SET.fullscreen && borderless) {
        ToggleBorderlessWindowed();  // ripristina dimensione/posizione precedenti
        if (GetScreenWidth() > 1600 || GetScreenHeight() > 1000)
            SetWindowSize(1440, 810);
        int mon = GetCurrentMonitor();
        SetWindowPosition((GetMonitorWidth(mon) - GetScreenWidth()) / 2,
                          (GetMonitorHeight(mon) - GetScreenHeight()) / 2);
        SetWindowFocused();
    }
    if (SET.vsync) SetWindowState(FLAG_VSYNC_HINT);
    else ClearWindowState(FLAG_VSYNC_HINT);
    cursorForce = true;  // il cambio finestra puo' resettare il cursore
}

static void updateThirdPersonCamera(bool active) {
    if (!cameraReady && P[myId].used) {
        camYaw = P[myId].aim;
        camPitch = 0.38f;
        cameraReady = true;
    }
    if (!active || !cursorCaptured) return;
    if (mouseDeltaSkip > 0) { mouseDeltaSkip--; (void)GetMouseDelta(); return; }
    Vector2 delta = GetMouseDelta();
    // Taglia gli spike (es. il ricentraggio del cursore bloccato su alcuni
    // sistemi): un singolo delta enorme faceva scattare la visuale.
    delta.x = clampf(delta.x, -80.f, 80.f);
    delta.y = clampf(delta.y, -80.f, 80.f);
    float sens = CAMERA_MOUSE_SENS * SET.mouseSens;
    camYaw += delta.x * sens;
    camPitch += (SET.invertY ? -delta.y : delta.y) * sens;
    // Evita capovolgimenti e mantiene la visuale sempre alle spalle del giocatore.
    camPitch = clampf(camPitch, 0.14f, 0.72f);
    camYaw = fmodf(camYaw, PI2);
    if (camYaw < 0.f) camYaw += PI2;
}

static bool pointInsideHouse(float x, float z, const Obj& h) {
    return h.type == O_HOUSE && x > h.x + 0.55f && x < h.x + h.w - 0.55f &&
           z > h.y + 0.55f && z < h.y + h.h - 0.55f;
}
static int camIgnoreHouseId = -1;  // casa in cui si trova il giocatore locale
static bool cameraWallAt(float x, float z) {
    int ix = (int)floorf(x), iz = (int)floorf(z);
    if (!W.inb(ix, iz)) return true;
    int oi = W.objAt(ix, iz);
    if (oi < 0) return false;
    // Dentro una casa il tetto e' rimosso e le pareti sono basse: la camera
    // puo' stare fuori dal perimetro senza essere schiacciata contro il muro
    // (prima si avvicinava a 1.65 e il personaggio riempiva lo schermo).
    if (oi == camIgnoreHouseId) return false;
    const Obj& o = W.objs[oi];
    // Alberi e cespugli sono billboard: non devono schiacciare la camera.
    // Case, pareti e ostacoli solidi invece non devono attraversare l'obiettivo.
    if (o.type == O_TREE || o.type == O_BUSH || o.type == O_FIRE) return false;
    return W.solid(ix, iz);
}

static void setupCamera(float x, float z, float dt = 0.f) {
    bool indoors = false;
    camIgnoreHouseId = -1;
    if (scene == S_GAME && P[myId].used) {
        for (int i = 0; i < (int)W.objs.size(); i++)
            if (pointInsideHouse(P[myId].rx, P[myId].rz, W.objs[i])) {
                indoors = true; camIgnoreHouseId = i; break;
            }
    }
    // Transizioni graduali: entrare/uscire da una casa o iniziare a mirare
    // non deve cambiare distanza e FOV di colpo in un singolo frame.
    camIndoorBlend = smoothTowards(camIndoorBlend, indoors ? 1.f : 0.f, 7.f, dt);
    camAimBlend = smoothTowards(camAimBlend, (scene == S_GAME && aimingRifle) ? 1.f : 0.f, 10.f, dt);
    const float pitch = clampf(camPitch + 0.16f * camIndoorBlend, 0.14f, 0.86f);
    const float requestedDist = (8.3f + (5.4f - 8.3f) * camIndoorBlend) * SET.camDist;
    const float targetY = 1.02f;
    float fx = cosf(camYaw), fz = sinf(camYaw);
    float flatDist = requestedDist * cosf(pitch);

    // Accorcia la distanza prima che la camera entri in una parete/casa.
    // Campionamento fitto: la prima collisione non deve "saltare" di 0.16
    // alla volta quando il raggio sfiora un angolo.
    float safeFlat = flatDist;
    for (float d = 0.35f; d <= flatDist; d += 0.08f) {
        float px = x - fx * d, pz = z - fz * d;
        if (cameraWallAt(px, pz) || cameraWallAt(px + 0.14f, pz) ||
            cameraWallAt(px - 0.14f, pz) || cameraWallAt(px, pz + 0.14f) ||
            cameraWallAt(px, pz - 0.14f)) {
            safeFlat = std::max(1.65f, d - 0.42f);
            break;
        }
    }
    // Distanza effettiva interpolata: rientra in fretta se un muro si
    // avvicina, si riallunga piano quando si libera. Senza questo, sfiorare
    // casse/rocce/angoli faceva oscillare la distanza (e lo zoom) ogni frame.
    if (camDistSmooth < 0.f || dt <= 0.f) camDistSmooth = safeFlat;
    else {
        float rate = safeFlat < camDistSmooth ? 22.f : 5.5f;
        if (safeFlat < camDistSmooth * 0.45f) rate = 40.f;  // muro vicinissimo: quasi subito
        camDistSmooth = smoothTowards(camDistSmooth, safeFlat, rate, dt);
    }
    float actualDist = camDistSmooth / std::max(0.65f, cosf(pitch));
    cam.target = Vector3{x, targetY, z};
    cam.position = Vector3{x - fx * camDistSmooth, targetY + actualDist * sinf(pitch),
                           z - fz * camDistSmooth};
    cam.up = Vector3{0, 1, 0};
    cam.fovy = (55.f + 2.f * camIndoorBlend) - 9.f * camAimBlend;
    cam.projection = CAMERA_PERSPECTIVE;

    // Billboard verticali: ruotano in yaw ma non si inclinano quando si guarda in alto/basso.
    gRightX = -sinf(camYaw); gRightZ = cosf(camYaw);
    gUy = 1.0f;
    gUpX = 0.0f; gUpZ = 0.0f;
}

static bool chatOpen = false, craftOpen = false;
static bool tutorialOpen = false;
static int tutorialStep = 0;
static string chatBuf;
static bool hover(Rectangle r) { return CheckCollisionPointRec(mouseR, r); }
static void updateMouse() {
    int ww = GetScreenWidth(), wh = GetScreenHeight();
    float sc = std::min(ww / (float)RW, wh / (float)RH);
    float ox = (ww - RW * sc) / 2, oy = (wh - RH * sc) / 2;
    if (cursorCaptured && scene == S_GAME) {
        // In modalita' mouse-look il puntatore virtuale resta al centro.
        mouseR = Vector2{RW * 0.5f, RH * 0.5f};
        mClick = false; // i click sono riservati all'interazione solo con TAB (mouse libero)
    } else {
        Vector2 m = GetMousePosition();
        mouseR = Vector2{(m.x - ox) / sc, (m.y - oy) / sc};
        mClick = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    }
    mDown = IsMouseButtonDown(MOUSE_BUTTON_LEFT);
    mClickR = IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) && !cursorCaptured;
}


// ------------------------------------------------------------ rete client
static void sendHello() {
    net::W w;
    w.u8(M_HELLO).str(cfgName).u8(cfgLook.hair).u8(cfgLook.hairCol).u8(cfgLook.skin).u8(cfgLook.shirt).u8(cfgLook.pants);
    sendToHost(w.b);
}
static void sendChatCmd(const string& s) {
    if (isHost) handleChat(0, s);
    else { net::W w; w.u8(M_CHAT).str(s); sendToHost(w.b); }
}
static void clientWelcome(net::R& r) {
    int id = r.u8();
    float sx = r.u16() / 100.f, sz = r.u16() / 100.f;
    int d = r.u16();
    float t = r.u16() / 60000.f;
    W.clear();
    uint32_t nr = r.u32();
    size_t pos = 0;
    for (uint32_t k = 0; k < nr && r.ok; k++) {
        int cnt = r.u8(), ty = r.u8();
        for (int c = 0; c < cnt && pos < W.tile.size(); c++) W.tile[pos++] = (uint8_t)ty;
    }
    uint32_t total = r.u32(), cnt = r.u32();
    if (total > 200000) return;
    W.objs.resize(total);
    for (uint32_t k = 0; k < cnt && r.ok; k++) {
        unsigned oid = r.u16();
        Obj o;
        o.type = r.u8(); o.x = (int16_t)r.u16(); o.y = (int16_t)r.u16(); o.w = r.u8(); o.h = r.u8();
        o.hp = (int16_t)r.u16(); o.state = (int16_t)r.u16();
        if (oid < total && r.ok) W.setObj((int)oid, o);
    }
    CARS.clear();
    int nc = r.u8();
    for (int k = 0; k < nc && r.ok; k++) {
        Car c;
        c.id = r.u16(); c.x = c.tx = r.u16() / 100.f; c.z = c.tz = r.u16() / 100.f;
        c.angle = r.u8() * (PI2 / 256.f); c.color = r.u8();
        c.driver = (int)r.u8() - 1; c.unlocked = r.u8() != 0; c.hp = (float)r.u8();
        if (r.ok) CARS[c.id] = c;
    }
    if (!r.ok) { toMenu("Dati del mondo non validi"); return; }
    W.spawnX = sx; W.spawnZ = sz;
    W.buildMini();
    for (auto& p : P) { if (p.sheet.id) UnloadTexture(p.sheet); PlayerS fresh; p = fresh; }
    myId = id % MAX_PLAYERS;
    PlayerS& me = P[myId];
    me.used = true; me.st = 2; me.id = myId; me.name = cfgName; me.look = cfgLook;
    me.x = me.tx = me.rx = sx; me.z = me.tz = me.rz = sz;
    Z.clear(); D.clear(); parts.clear(); tracers.clear();
    crateUiId = -1; crateUiSlots.clear(); invOpen = false;
    day = d; tod = t; gameStarted = true; gameOver = false; scene = S_GAME;
    camX = sx; camZ = sz;
    cameraReady = false;
    cameraMouseLock = true;
}
static void clientSnap(net::R& r) {
    day = r.u16(); tod = r.u16() / 60000.f;
    int n = r.u8();
    for (int k = 0; k < n; k++) {
        int id = r.u8();
        float x = r.u16() / 100.f, z = r.u16() / 100.f, aim = r.u8() * (PI2 / 256.f);
        int fl = r.u8(), hp = r.u8(), hunger = r.u8(), held = r.u8();
        if (!r.ok) return;
        PlayerS& q = P[id % MAX_PLAYERS];
        bool first = !q.used;
        q.used = true; q.st = 2; q.id = id;
        q.tx = x; q.tz = z; q.hp = (float)hp; q.hunger = (float)hunger; q.held = held;
        q.alive = fl & 1; q.atk = fl & 2; q.inCar = (fl & 8) ? -2 : -1;
        if (id != myId) { q.aim = aim; q.moving = fl & 4; if (first || (q.rx == 0 && q.rz == 0)) { q.rx = x; q.rz = z; } }
    }
    std::set<int> seen;
    int nz = r.u16();
    for (int k = 0; k < nz; k++) {
        int id = r.u16(), kind = r.u8();
        float x = r.u16() / 100.f, z = r.u16() / 100.f;
        int hpPct = r.u8();
        float aim = r.u8() * (PI2 / 256.f);
        int mv = r.u8();
        if (!r.ok) return;
        auto it = Z.find(id);
        if (it == Z.end()) { Zombie zb; zb.id = id; zb.x = x; zb.z = z; it = Z.emplace(id, zb).first; }
        Zombie& zb = it->second;
        zb.kind = kind % 3; zb.tx = x; zb.tz = z; zb.maxhp = 100; zb.hp = (float)hpPct; zb.aim = aim; zb.moving = mv;
        seen.insert(id);
    }
    for (auto it = Z.begin(); it != Z.end();) { if (!seen.count(it->first)) it = Z.erase(it); else ++it; }
    D.clear();
    int nd = r.u16();
    for (int k = 0; k < nd; k++) {
        Drop d;
        d.id = r.u16(); d.item = r.u8(); d.n = r.u8(); d.x = r.u16() / 100.f; d.z = r.u16() / 100.f;
        if (!r.ok) return;
        D[d.id] = d;
    }
    int ncars = r.u8();
    for (int k = 0; k < ncars; k++) {
        int cid = r.u16();
        float cx = r.u16() / 100.f, cz = r.u16() / 100.f;
        float ang = r.u8() * (PI2 / 256.f);
        int col = r.u8(), drv = (int)r.u8() - 1, unl = r.u8(), chp = r.u8();
        if (!r.ok) return;
        auto it = CARS.find(cid);
        if (it == CARS.end()) { Car c; c.id = cid; c.x = cx; c.z = cz; it = CARS.emplace(cid, c).first; }
        Car& c = it->second;
        c.tx = cx; c.tz = cz; c.angle = ang; c.color = col; c.driver = drv; c.unlocked = unl != 0; c.hp = (float)chp;
        if (drv >= 0 && drv < MAX_PLAYERS) P[drv].inCar = cid;
    }
    int no = r.u16();
    for (int k = 0; k < no; k++) {
        unsigned id = r.u16();
        Obj o;
        o.type = r.u8(); o.x = (int16_t)r.u16(); o.y = (int16_t)r.u16(); o.w = r.u8(); o.h = r.u8();
        o.hp = (int16_t)r.u16(); o.state = (int16_t)r.u16();
        if (!r.ok) return;
        if (id < 200000) W.setObj((int)id, o);
    }
    int ne = r.u8();
    for (int k = 0; k < ne; k++) {
        Ev e;
        e.t = r.u8(); e.a = r.u16() / 100.f; e.b = r.u16() / 100.f; e.c = r.u16() / 100.f; e.d = r.u16() / 100.f;
        if (!r.ok) return;
        applyEv(e);
    }
}
static void handleServer(const vector<uint8_t>& m) {
    net::R r(m);
    int t = r.u8();
    switch (t) {
        case M_WELCOME: clientWelcome(r); break;
        case M_PLIST: {
            int n = r.u8();
            for (int k = 0; k < n; k++) {
                int id = r.u8() % MAX_PLAYERS;
                string nm = r.str();
                Look L;
                L.hair = r.u8(); L.hairCol = r.u8(); L.skin = r.u8(); L.shirt = r.u8(); L.pants = r.u8();
                if (!r.ok) return;
                PlayerS& q = P[id];
                q.used = true; q.st = 2; q.id = id; q.name = nm; q.look = L;
            }
            break;
        }
        case M_SNAP: if (scene == S_GAME) clientSnap(r); break;
        case M_INV:
            for (auto& s : P[myId].inv) { s.item = r.u8(); s.n = r.u8(); }
            break;
        case M_TEXT: { int kind = r.u8(); string s = r.str(); if (r.ok) onText(kind, s); break; }
        case M_GAMEOVER: goDays = r.u16(); goKills = r.u16(); gameOver = true; scene = S_OVER; break;
        case M_REJECT: toMenu(r.str()); break;
        case M_CRATELOOT: {
            int cid = r.u16(), n = r.u8();
            crateUiSlots.clear();
            for (int k = 0; k < n; k++) { Slot sl; sl.item = r.u8(); sl.n = r.u8(); crateUiSlots.push_back(sl); }
            if (r.ok) crateUiId = cid == 0xFFFF ? -1 : cid;
            break;
        }
        case M_SETPOS: {
            float x = r.u16() / 100.f, z = r.u16() / 100.f;
            PlayerS& me = P[myId];
            me.x = me.rx = me.tx = x; me.z = me.rz = me.tz = z;
            break;
        }
    }
}
static void clientNetPump() {
    if (connecting) {
        if (cpeer.ws) {
            if (cpeer.wsState() == 2) {
                connecting = false;
                vector<uint8_t> m = {3};
                m.insert(m.end(), relayCode.begin(), relayCode.end());
                cpeer.send(m);
                relayStage = 2;
                netStatus = "Ingresso nella stanza " + relayCode + " ...";
            } else if (cpeer.wsState() == 3 || GetTime() - connectT > 90.0) {
                cpeer.close();
                connecting = false; relayMode = false; relayStage = 0;
                netStatus = "Impossibile connettersi al server stanze.";
            }
            return;
        }
        int r = net::connectPoll(connFd);
        if (r == 1) {
            connecting = false;
            cpeer = net::Peer();
            cpeer.fd = connFd;
            if (relayMode) {
                vector<uint8_t> m = {3};
                m.insert(m.end(), relayCode.begin(), relayCode.end());
                cpeer.send(m);  // entra nella stanza sul relay
                relayStage = 2;
                netStatus = "Ingresso nella stanza " + relayCode + " ...";
            } else {
                sendHello();
                scene = S_LOBBY;
                netStatus = "";
            }
        } else if (r < 0 || GetTime() - connectT > 8.0) {
            net::closeSock(connFd);
            connFd = -1; connecting = false; relayMode = false; relayStage = 0;
            netStatus = "Impossibile connettersi alla stanza.";
        }
        return;
    }
    if (isHost || cpeer.fd < 0) return;
    cpeer.pump();
    vector<uint8_t> m;
    while (cpeer.fd >= 0 && cpeer.pop(m)) {
        if (relayMode && relayStage == 2) {
            if (m.size() >= 3 && m[0] == 4 && m[1] == 1) {
                relayStage = 3;
                sendHello();
                scene = S_LOBBY;
                netStatus = "";
            } else {
                cpeer.close();
                relayMode = false; relayStage = 0;
                netStatus = "Codice non valido o stanza piena.";
                return;
            }
        } else if (relayMode && m.size() >= 2 && m[0] == 7) {
            handleServer(vector<uint8_t>(m.begin() + 1, m.end()));
        } else if (!relayMode) handleServer(m);
    }
    if (cpeer.fd >= 0 && cpeer.dead) toMenu("Connessione persa.");
}

// ------------------------------------------------------------ azioni UI
static void uiInvSwap(int a, int b) {
    if (isHost) invSwap(P[myId], a, b);
    else { net::W w; w.u8(M_INVACT).u8(0).u8(a).u8(b); sendToHost(w.b); }
}
static void uiInvDrop(int slot, int n) {  // n=0 tutto
    if (isHost) dropSlot(P[myId], slot, n);
    else { net::W w; w.u8(M_INVACT).u8(1).u8(slot).u8(n); sendToHost(w.b); }
}
static void uiCrateAction(int act, int idx) {  // 0 chiudi, 1 prendi idx, 2 prendi tutto
    if (isHost) {
        if (act == 0) closeCrate(P[myId]);
        else takeFromCrate(P[myId], act == 2 ? -1 : idx);
    } else {
        net::W w; w.u8(M_CRATE).u8(act).u8((uint8_t)(int8_t)idx); sendToHost(w.b);
        if (act == 0) { crateUiId = -1; crateUiSlots.clear(); }
    }
}

// ------------------------------------------------------------ input locale
static Input gatherInput(PlayerS& me) {
    Input in;
    in.aim = me.aim;
    if (chatOpen || paused || tutorialOpen || craftOpen || invOpen || crateUiId >= 0 || !me.alive) return in;
    if (me.inCar >= 0) {  // guida: W/S gas e retromarcia, A/D sterzo
        if (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP)) in.throttle += 1.f;
        if (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN)) in.throttle -= 1.f;
        if (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT)) in.steer -= 1.f;
        if (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT)) in.steer += 1.f;
        in.brake = IsKeyDown(KEY_SPACE);
        in.sprint = IsKeyDown(KEY_LEFT_SHIFT);
        return in;
    }
    float forward = 0.f, side = 0.f;
    if (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP)) forward += 1.f;
    if (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN)) forward -= 1.f;
    if (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT)) side -= 1.f;
    if (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT)) side += 1.f;
    // Movimento relativo alla camera, come nei classici action game in terza persona.
    float fx = cosf(camYaw), fz = sinf(camYaw);
    float rx = -fz, rz = fx;
    in.mx = fx * forward + rx * side;
    in.mz = fz * forward + rz * side;
    in.sprint = IsKeyDown(KEY_LEFT_SHIFT);
    in.atk = cameraMouseLock && cursorCaptured && mDown;
    // Mira col Fucile: tasto destro tenuto premuto con il Fucile selezionato.
    // Solo in questo stato (o con TAB/mouse libero) compare il puntatore.
    in.aiming = cameraMouseLock && cursorCaptured &&
                me.inv[me.sel].item == I_RIFLE &&
                IsMouseButtonDown(MOUSE_BUTTON_RIGHT);
    // Il corpo ruota solo quando si muove o attacca, non quando si orbita con la camera.
    // Mirando col fucile invece segue sempre la camera: i colpi vanno dove
    // punta il mirino al centro, anche mentre ci si muove di lato.
    if (in.aiming) in.aim = camYaw;
    else if (hypotf(in.mx, in.mz) > 0.1f) in.aim = atan2f(in.mz, in.mx);
    else if (in.atk) in.aim = camYaw;
    return in;
}

static float sendAcc = 0;
static bool latchI = false, latchU = false, latchRepair = false;

static void gameUpdate(float dt) {
    gameTime += dt;
    PlayerS& me = P[myId];
    bool wasTyping = chatOpen;
    // TAB (o I): mouse libero + pannello inventario per gestire gli oggetti.
    if (!chatOpen && !paused && !tutorialOpen && !craftOpen && crateUiId < 0 && me.alive &&
        (IsKeyPressed(KEY_TAB) || IsKeyPressed(KEY_I))) {
        invOpen = !invOpen;
        cameraMouseLock = !invOpen;
    }
    if (!chatOpen && !paused && !tutorialOpen && (IsKeyPressed(KEY_T) || IsKeyPressed(KEY_ENTER))) {
        chatOpen = true; chatBuf.clear();
        while (GetCharPressed() > 0) {}
    } else if (chatOpen) {
        int ch;
        while ((ch = GetCharPressed()) > 0) if (ch >= 32 && ch < 127 && chatBuf.size() < 120) chatBuf.push_back((char)ch);
        if ((IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) && !chatBuf.empty()) chatBuf.pop_back();
        if (IsKeyPressed(KEY_ENTER)) { if (!chatBuf.empty()) sendChatCmd(chatBuf); chatOpen = false; }
        if (IsKeyPressed(KEY_ESCAPE)) chatOpen = false;
    }
    if (!wasTyping && IsKeyPressed(KEY_ESCAPE)) {
        if (crateUiId >= 0) uiCrateAction(0, -1);
        else if (invOpen) { invOpen = false; cameraMouseLock = true; }
        else if (tutorialOpen) tutorialOpen = false;
        else if (craftOpen) craftOpen = false;
        else paused = !paused;
    }
    if (!chatOpen && !paused && IsKeyPressed(KEY_H)) {
        tutorialOpen = !tutorialOpen;
        if (tutorialOpen) tutorialStep = 0;
    }
    if (tutorialOpen) {
        if (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_ENTER)) tutorialStep = std::min(5, tutorialStep + 1);
        if (IsKeyPressed(KEY_LEFT)) tutorialStep = std::max(0, tutorialStep - 1);
    }

    if (tpPromptT > 0) {
        tpPromptT -= dt;
        if (!chatOpen && !paused) {
            if (IsKeyPressed(KEY_Y)) { sendChatCmd("/tpa"); tpPromptT = 0; }
            else if (IsKeyPressed(KEY_N)) { sendChatCmd("/tpd"); tpPromptT = 0; }
        }
    }

    bool eI = false, eU = false, eRepair = false;
    if (crateUiId >= 0 && IsKeyPressed(KEY_E)) uiCrateAction(0, -1);
    else if (!chatOpen && !paused && !tutorialOpen && !invOpen && me.alive) {
        eI = IsKeyPressed(KEY_E);
        eU = IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) || IsKeyPressed(KEY_F);
        eRepair = IsKeyPressed(KEY_R);
        for (int k = 0; k < 8; k++) if (IsKeyPressed(KEY_ONE + k)) me.sel = k + (IsKeyDown(KEY_LEFT_SHIFT) ? 8 : 0);
        float wv = GetMouseWheelMove();
        if (wv != 0) me.sel = ((me.sel - (wv > 0 ? 1 : -1)) % INV_SLOTS + INV_SLOTS) % INV_SLOTS;
        if (IsKeyPressed(KEY_C)) craftOpen = !craftOpen;
        if (IsKeyPressed(KEY_Q))  // Q lascia tutto, SHIFT+Q lascia 1
            uiInvDrop(me.sel, IsKeyDown(KEY_LEFT_SHIFT) ? 1 : 0);
    }
    bool cameraActive = !chatOpen && !paused && !tutorialOpen && !craftOpen && !invOpen && crateUiId < 0 && me.alive;
    updateThirdPersonCamera(cameraActive && cameraMouseLock);
    Input in = gatherInput(me);
    if (!isHost && me.inCar >= 0) {  // l'auto la simula l'host: segui lo snapshot
        float k = std::min(1.f, dt * 14.f);
        me.x += (me.tx - me.x) * k; me.z += (me.tz - me.z) * k;
        me.rx = me.x; me.rz = me.z;
    }
    stepMove(me, in, dt);
    me.driveThrottle = in.throttle; me.driveSteer = in.steer;
    me.driveBrake = in.brake; me.driveBoost = in.sprint && me.inCar >= 0;
    me.held = me.inv[me.sel].item;
    me.atk = in.atk;
    me.aiming = in.aiming;
    aimingRifle = in.aiming;

    if (isHost) {
        if (eI) interact(me);
        if (eU) useItem(me);
        if (eRepair) repairDoor(me);
        hostUpdate(dt);
        hostNetPump();
    } else {
        latchI |= eI; latchU |= eU; latchRepair |= eRepair;
        sendAcc += dt;
        if (sendAcc >= 1.f / 30.f && cpeer.fd >= 0) {
            sendAcc = 0;
            unsigned fl = (in.atk ? 1 : 0) | (in.sprint ? 2 : 0) | (me.moving ? 4 : 0) | (latchI ? 8 : 0) | (latchU ? 16 : 0) | (latchRepair ? 32 : 0) | (in.aiming ? 64 : 0);
            net::W w;
            w.u8(M_INPUT).u8(fl).u8((int)(fmodf(me.aim + PI2 * 4, PI2) / PI2 * 256) & 255)
                .u16((unsigned)(me.x * 100)).u16((unsigned)(me.z * 100)).u8(me.sel);
            sendToHost(w.b);
            if (me.inCar >= 0) {
                net::W dw;
                dw.u8(M_DRIVE).u8((uint8_t)(int8_t)(in.throttle * 100))
                    .u8((uint8_t)(int8_t)(in.steer * 100)).u8(in.brake ? 1 : 0);
                sendToHost(dw.b);
            }
            latchI = latchU = latchRepair = false;
        }
        tod += dt / DAY_LEN;
        if (tod > 1) tod -= 1;
    }

    // interpolazione visiva
    for (int i = 0; i < MAX_PLAYERS; i++) {
        PlayerS& p = P[i];
        if (!p.used || i == myId) continue;
        float k = std::min(1.f, dt * 12.f);
        float ox = p.rx, oz = p.rz;
        p.rx += (p.tx - p.rx) * k; p.rz += (p.tz - p.rz) * k;
        p.moving = hypotf(p.rx - ox, p.rz - oz) > dt * 0.4f;
        if (p.moving) p.anim += dt;
        p.hurt -= dt;
    }
    me.hurt -= dt;
    if (!isHost)
        for (auto& kv : CARS) {
            Car& c = kv.second;
            float k = std::min(1.f, dt * 14.f);
            c.x += (c.tx - c.x) * k; c.z += (c.tz - c.z) * k;
        }
    if (!isHost)
        for (auto& kv : Z) {
            Zombie& z = kv.second;
            float k = std::min(1.f, dt * 12.f);
            z.x += (z.tx - z.x) * k; z.z += (z.tz - z.z) * k;
            if (z.moving) z.anim += dt;
        }
    updateParts(dt);
    clientNetPump();
}
