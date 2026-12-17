#pragma once
// Stato globale di gioco condiviso da host e client + funzioni di utilita'.
#include <atomic>
#include <cctype>
#include <cstdio>
#include <set>
#include <string>
#include <unordered_map>

#include "art.hpp"
#include "net.hpp"
#include "world.hpp"

using std::string;
using std::vector;
using std::unordered_map;

constexpr int RW = 480, RH = 270;  // risoluzione "16 bit" interna
constexpr float PI2 = 6.2831853f;

enum Scene { S_MENU, S_CHAR, S_JOIN, S_LOBBY, S_GAME, S_OVER, S_SETTINGS };
static void toMenu(const string& msg);  // definita in menus.hpp
static void sendToPlayer(int i, const vector<uint8_t>& b);  // in fondo al file

struct Slot { uint8_t item = 0, n = 0; };
struct Input { float mx = 0, mz = 0, aim = 0; bool atk = false, sprint = false, aiming = false;
               float throttle = 0, steer = 0; bool brake = false; };  // guida auto

struct PlayerS {
    bool used = false;
    int st = 0;  // 0 libero, 1 connesso (attende HELLO), 2 pronto
    int id = 0;
    string name;
    Look look;
    int lookKey = -1;
    Texture2D sheet{};
    float x = 0, z = 0, tx = 0, tz = 0, rx = 0, rz = 0;  // sim / target / render
    float aim = 0, anim = 0, hurt = 0;
    float hp = 100, hunger = 100, stam = 100;
    bool alive = true, atk = false, moving = false, exhaust = false, aiming = false;
    int inCar = -1;                 // id auto guidata, -1 a piedi
    int openCrate = -1;             // cassa aperta nel menu (host)
    float driveThrottle = 0, driveSteer = 0; bool driveBrake = false, driveBoost = false;
    Slot inv[INV_SLOTS];
    int sel = 0;
    bool invDirty = true;
    int held = 0;
    // solo host
    net::Peer peer;
    float atkCd = 0, hungerT = 0, posLock = 0, tpCd = 0, pendT = 0;
    int pendFrom = -1, pendMode = 0, tpMode = 1, kills = 0;  // tpMode: 0 nessuno, 1 chiedi, 2 tutti
};

struct Zombie {
    int id = 0, kind = 0;
    float x = 0, z = 0, tx = 0, tz = 0, hp = 50, maxhp = 50, aim = 0, anim = 0, hurt = 0, atkCd = 0;
    float kbx = 0, kbz = 0, stuckT = 0, avoidT = 0, avoidSign = 1, nx = 0, nz = 0, noiseT = 0, wanderT = 0, wa = 0, wallT = 0;
    bool wanderGo = false, dead = false, moving = false;
};
struct Drop { int id = 0; uint8_t item = 0, n = 0; float x = 0, z = 0, life = 300, delay = 0; };
struct Part { float x, y, z, vx, vy, vz, life, max; Color c; float s; };
struct Ev { uint8_t t; float a = 0, b = 0, c = 0, d = 0; };
struct Tracer { float x1, z1, x2, z2, life; };
struct ChatLine { string s; float t; Color c; };
struct Car {
    int id = 0;
    float x = 0, z = 0, tx = 0, tz = 0;   // sim / target di rete
    float angle = 0, speed = 0;
    int driver = -1;                       // id giocatore, -1 parcheggiata
    int color = 0;
    bool unlocked = false;                 // sbloccata con le chiavi
    float hp = 100.f;                      // resistenza: urti la danneggiano
    float crashCd = 0.f;                   // anti-danno continuo da strisciamento
};
// Impostazioni locali (salvate in dead_pixels.cfg)
struct Settings {
    bool fullscreen = false;
    float mouseSens = 1.0f;   // moltiplicatore 0.4..2.2
    bool invertY = false;
    bool showHints = false;   // scritte di aiuto a schermo (default: pulito)
    bool vsync = true;
    float camDist = 1.0f;     // moltiplicatore distanza camera 0.75..1.35
    string relayAddr;  // server relay stanze (vuoto = il PC host fa da server, UPnP)
};

// ----------------------------------------------------------------- globali
static art::Assets& AS = art::A;
static Rng gRng(1);
static Scene scene = S_MENU;
static World W;
static PlayerS P[MAX_PLAYERS];
static int myId = 0;
static bool isHost = false, gameStarted = false, gameOver = false, paused = false;
static bool cameraMouseLock = true; // TAB: cursore libero / visuale bloccata
static Settings SET;
static Scene settingsReturn = S_MENU;
static unordered_map<int, Car> CARS;
static unordered_map<int, vector<Slot>> crateLoot;  // contenuto casse (host)
static int cratesSinceKey = 0;  // garanzia: chiavi entro poche casse
// Stato UI locale: menu cassa e pannello inventario
static int crateUiId = -1;
static vector<Slot> crateUiSlots;
static bool invOpen = false;
// Online tramite server relay: host e client si collegano in uscita al
// relay, la stanza si crea li' e si entra con un codice breve. Niente
// port forwarding ne' IP pubblico. relayStage: 1 connessione, 2 attesa
// risposta (codice/ingresso), 3 pronto.
static bool relayMode = false;
static net::Peer relayPeer;
static int relayStage = 0;
static string relayCode;
// UPnP per la stanza hostata dal PC: 0 fermo, 1 in corso, 2 porta aperta
// (codice valido su internet), 3 non riuscito (codice solo LAN).
static std::atomic<int> upnpState{0};
static string upnpExtIP;
static string upnpErr;
static unordered_map<int, Zombie> Z;
static unordered_map<int, Drop> D;
static vector<Part> parts;
static vector<Tracer> tracers;
static vector<Ev> evOut;
static vector<ChatLine> chatLog;
static std::set<int> bushWait;
static int nextZid = 1, nextDid = 1, day = 1, goDays = 0, goKills = 0;
static float tod = 0.3f, tpPromptT = 0, gameTime = 0;
static bool hordeDone = false;
static intptr_t listenFd = -1, connFd = -1;
static net::Peer cpeer;
static bool connecting = false;
static double connectT = 0;
static string netStatus, hostIPtxt, joinTxt, lanIP, roomCode;
static uint16_t hostPort = DEFAULT_PORT;
static string cfgName = "Survivor";
static Look cfgLook;

static float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static float rf(float a, float b) { return a + (b - a) * gRng.f(); }
static float dayLight(float t) {
    if (t < 0.52f) return 1;
    if (t < 0.64f) return 1 - (t - 0.52f) / 0.12f;
    if (t < 0.90f) return 0;
    return (t - 0.90f) / 0.10f;
}
static string lower(string s) { for (auto& c : s) c = (char)tolower((unsigned char)c); return s; }
static vector<string> splitWs(const string& s) {
    vector<string> r; string cur;
    for (char c : s) {
        if (c == ' ') { if (!cur.empty()) { r.push_back(cur); cur.clear(); } }
        else cur.push_back(c);
    }
    if (!cur.empty()) r.push_back(cur);
    return r;
}
static string sanitizeName(const string& s) {
    string o;
    for (char c : s) {
        if (c == ' ') c = '_';
        if (c >= 33 && c < 127 && c != '/') o.push_back(c);
    }
    if (o.size() > 12) o.resize(12);
    return o;
}

// ----------------------------------------------------------------- collisioni
static bool blockedAt(float x, float z, float r) {
    int x0 = (int)floorf(x - r), x1 = (int)floorf(x + r), z0 = (int)floorf(z - r), z1 = (int)floorf(z + r);
    for (int j = z0; j <= z1; j++)
        for (int i = x0; i <= x1; i++)
            if (W.solid(i, j)) return true;
    return false;
}
static void moveEnt(float& x, float& z, float dx, float dz, float r) {
    if (blockedAt(x, z, r)) { x += dx; z += dz; return; }  // intrappolato: lascia uscire
    if (!blockedAt(x + dx, z, r)) x += dx;
    if (!blockedAt(x, z + dz, r)) z += dz;
}
static bool freeSpotNear(float& x, float& z) {
    for (int k = 0; k < 30; k++) {
        float a = k * 0.7f, r = 0.9f + 0.15f * k;
        float nx = x + cosf(a) * r, nz = z + sinf(a) * r;
        if (!blockedAt(nx, nz, 0.3f)) { x = nx; z = nz; return true; }
    }
    return false;
}

// ----------------------------------------------------------------- chat
static void addChat(const string& s, Color c) {
    chatLog.push_back({s, 12.f, c});
    if (chatLog.size() > 40) chatLog.erase(chatLog.begin());
}
static void onText(int kind, const string& s) {
    Color c = kind == 1 ? Color{255, 230, 120, 255} : kind == 3 ? Color{255, 160, 90, 255}
            : kind == 2 ? Color{120, 220, 255, 255} : Color{245, 245, 245, 255};
    addChat(s, c);
    if (kind == 2) tpPromptT = 25.f;
}

// ----------------------------------------------------------------- inventario
static int invCount(const PlayerS& p, int item) {
    int n = 0;
    for (auto& s : p.inv) if (s.item == item) n += s.n;
    return n;
}
static bool invTake(PlayerS& p, int item, int n) {
    if (invCount(p, item) < n) return false;
    for (auto& s : p.inv)
        if (s.item == item && n > 0) {
            int t = std::min<int>(n, s.n);
            s.n = (uint8_t)(s.n - t); n -= t;
            if (!s.n) s.item = 0;
        }
    p.invDirty = true;
    return true;
}
static int invGive(PlayerS& p, int item, int n) {  // ritorna il resto non inserito
    int st = itemDef(item).stack;
    for (auto& s : p.inv)
        if (s.item == item && n > 0) { int t = std::min(n, st - (int)s.n); if (t > 0) { s.n = (uint8_t)(s.n + t); n -= t; } }
    for (auto& s : p.inv)
        if (s.item == 0 && n > 0) { int t = std::min(n, st); s.item = (uint8_t)item; s.n = (uint8_t)t; n -= t; }
    p.invDirty = true;
    return n;
}
static void spawnDrop(int item, int n, float x, float z, float delay = 0) {
    Drop d;
    d.id = nextDid++;
    if (nextDid > 60000) nextDid = 1;
    d.item = (uint8_t)item; d.n = (uint8_t)n; d.x = x; d.z = z; d.delay = delay;
    D[d.id] = d;
}
static void giveOrDrop(PlayerS& p, int item, int n) {
    int left = invGive(p, item, n);
    if (left > 0) spawnDrop(item, left, p.x + rf(-0.5f, 0.5f), p.z + rf(-0.5f, 0.5f), 1.f);
}

// ----------------------------------------------------------------- particelle / eventi
static void spawnPart(float x, float y, float z, float vx, float vy, float vz, float life, Color c, float s) {
    if (parts.size() > 600) return;
    parts.push_back({x, y, z, vx, vy, vz, life, life, c, s});
}
static void applyEv(const Ev& e) {
    switch (e.t) {
        case EV_BLOOD:
            for (int i = 0; i < 7; i++) spawnPart(e.a, 0.6f, e.b, rf(-2, 2), rf(1, 3), rf(-2, 2), 0.5f, Color{190, 30, 40, 255}, 0.09f);
            break;
        case EV_SHOT:
            tracers.push_back({e.a, e.b, e.c, e.d, 0.08f});
            for (int i = 0; i < 4; i++) spawnPart(e.c, 0.5f, e.d, rf(-2, 2), rf(0.5f, 2), rf(-2, 2), 0.3f, Color{255, 220, 90, 255}, 0.07f);
            break;
        case EV_SWING:
            for (int i = 0; i < 6; i++) {
                float a = e.c + (i - 2.5f) * 0.22f;
                spawnPart(e.a + cosf(a) * 0.9f, 0.7f, e.b + sinf(a) * 0.9f, cosf(a) * 1.5f, 0.2f, sinf(a) * 1.5f, 0.15f, Color{255, 255, 255, 255}, 0.08f);
            }
            break;
        case EV_TELE:
            for (int i = 0; i < 14; i++) spawnPart(e.a + rf(-0.4f, 0.4f), 0.1f, e.b + rf(-0.4f, 0.4f), 0, rf(1.5f, 3.5f), 0, 0.7f, Color{120, 230, 255, 255}, 0.09f);
            break;
        case EV_HURTP: P[(int)e.a % MAX_PLAYERS].hurt = 0.25f; break;
        case EV_CHOP:
            for (int i = 0; i < 5; i++) spawnPart(e.a, 0.5f, e.b, rf(-1.5f, 1.5f), rf(1, 3), rf(-1.5f, 1.5f), 0.5f, Color{150, 100, 56, 255}, 0.07f);
            break;
    }
}
// Genera un evento: applicato subito in locale e inviato ai client nel prossimo snapshot.
static void emit(const Ev& e) { applyEv(e); evOut.push_back(e); }

static void updateParts(float dt) {
    for (size_t i = 0; i < parts.size();) {
        Part& p = parts[i];
        p.life -= dt;
        p.x += p.vx * dt; p.z += p.vz * dt; p.y += p.vy * dt;
        p.vy -= 9.f * dt;
        if (p.y < 0) { p.y = 0; p.vy = 0; p.vx *= 0.8f; p.vz *= 0.8f; }
        if (p.life <= 0) { parts[i] = parts.back(); parts.pop_back(); } else i++;
    }
    for (size_t i = 0; i < tracers.size();) {
        tracers[i].life -= dt;
        if (tracers[i].life <= 0) { tracers[i] = tracers.back(); tracers.pop_back(); } else i++;
    }
    for (auto& c : chatLog) c.t -= dt;
}

// ----------------------------------------------------------------- invio testo (host)
static void sendText(int pid, int kind, const string& s) {
    for (int i = 0; i < MAX_PLAYERS; i++) {
        if (!P[i].used || P[i].st != 2) continue;
        if (pid >= 0 && pid != i) continue;
        if (i == 0) onText(kind, s);
        else { net::W w; w.u8(M_TEXT).u8(kind).str(s); sendToPlayer(i, w.b); }
    }
}

static int lookKey(const Look& l) {
    return l.hair | (l.hairCol << 2) | (l.skin << 5) | (l.shirt << 8) | (l.pants << 11);
}
static Texture2D sheetOf(PlayerS& p) {
    int key = lookKey(p.look);
    if (p.sheet.id == 0 || p.lookKey != key) {
        if (p.sheet.id) UnloadTexture(p.sheet);
        p.sheet = art::makeChar(p.look, 0);
        p.lookKey = key;
    }
    return p.sheet;
}

// Invio messaggi di gioco tenendo conto del relay: in modalita' relay i
// messaggi viaggiano in busta [7][slot] sull'unica connessione al server.
static void sendToPlayer(int i, const vector<uint8_t>& b) {
    if (relayMode) {
        vector<uint8_t> m = {7, (uint8_t)i};
        m.insert(m.end(), b.begin(), b.end());
        relayPeer.send(m);
    } else P[i].peer.send(b);
}
static bool canSendPlayer(int i) {
    return relayMode ? relayPeer.fd >= 0 : P[i].peer.fd >= 0;
}
