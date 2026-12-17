#pragma once
// Menu principale, personaggio, unisciti, lobby, pausa, game over, impostazioni.
#include <fstream>
#include <thread>

#include "render.hpp"

static int activeField = -1;
static bool quitReq = false;

// Pulsante dei menu: arrotondato, barra di accento e ingrandimento al passaggio.
static bool button(Rectangle r, const char* t, bool en = true) {
    bool h = en && hover(r);
    Rectangle rr = h ? Rectangle{r.x - 3, r.y - 1, r.width + 6, r.height + 2} : r;
    DrawRectangleRounded(Rectangle{rr.x + 2, rr.y + 3, rr.width, rr.height}, 0.28f, 6, Color{0, 0, 0, 150});
    DrawRectangleRounded(rr, 0.28f, 6, h ? Color{116, 84, 182, 255}
                                          : en ? Color{54, 44, 100, 255} : Color{42, 40, 58, 255});
    DrawRectangleRoundedLines(rr, 0.28f, 6, h ? Color{255, 220, 110, 255}
                                               : en ? Color{150, 130, 210, 255} : Color{90, 90, 110, 255});
    if (h) DrawRectangle((int)rr.x + 5, (int)rr.y + 4, 3, (int)rr.height - 8, Color{255, 220, 110, 255});
    int sz = r.height >= 24 ? 12 : 10;
    txtC(t, (int)(rr.x + rr.width / 2), (int)(rr.y + (rr.height - sz) / 2), sz,
         en ? WHT : Color{130, 130, 150, 255});
    return h && mClick;
}
static bool toggleRow(Rectangle r, const char* label, bool& value) {
    txt(label, (int)r.x, (int)r.y + 4, 11, WHT);
    Rectangle pill{r.x + r.width - 52, r.y, 52, 20};
    bool h = hover(pill) || hover(r);
    DrawRectangleRounded(pill, 0.5f, 8, value ? Color{64, 168, 96, 255} : Color{70, 66, 92, 255});
    DrawRectangleRoundedLines(pill, 0.5f, 8, h ? Color{255, 220, 110, 255} : Color{130, 112, 190, 255});
    DrawCircle((int)(value ? pill.x + pill.width - 11 : pill.x + 11), (int)(pill.y + 10), 8, WHT);
    txtC(value ? "ON" : "OFF", (int)(pill.x + (value ? 16 : 36)), (int)pill.y + 5, 9, WHT);
    if (mClick && hover(pill)) { value = !value; return true; }
    return false;
}
static bool sliderRow(Rectangle r, const char* label, float& value, float lo, float hi) {
    txt(label, (int)r.x, (int)r.y + 4, 11, WHT);
    Rectangle track{r.x + r.width - 150, r.y + 7, 104, 6};
    float f = clampf((value - lo) / (hi - lo), 0.f, 1.f);
    DrawRectangleRounded(track, 0.5f, 4, Color{52, 46, 84, 255});
    DrawRectangleRounded(Rectangle{track.x, track.y, track.width * f, track.height}, 0.5f, 4,
                         Color{150, 110, 230, 255});
    DrawCircle((int)(track.x + track.width * f), (int)(track.y + 3), 8, Color{255, 220, 110, 255});
    DrawCircle((int)(track.x + track.width * f), (int)(track.y + 3), 5, Color{90, 64, 160, 255});
    char buf[16];
    snprintf(buf, sizeof buf, "%d%%", (int)(value * 100 + 0.5f));
    txt(buf, (int)(track.x + track.width + 8), (int)r.y + 4, 11, Color{255, 240, 170, 255});
    Rectangle hit{track.x - 6, r.y, track.width + 12, 20};
    if (mDown && hover(hit)) {
        float nf = clampf((mouseR.x - track.x) / track.width, 0.f, 1.f);
        value = lo + nf * (hi - lo);
        return true;
    }
    return false;
}

static void textField(int id, Rectangle r, string& s, size_t maxLen, const char* placeholder) {
    if (mClick) { if (hover(r)) activeField = id; else if (activeField == id) activeField = -1; }
    DrawRectangleRounded(r, 0.22f, 6, Color{16, 13, 36, 255});
    DrawRectangleRoundedLines(r, 0.22f, 6, activeField == id ? Color{255, 220, 80, 255} : Color{120, 110, 170, 255});
    if (activeField == id) {
        int ch;
        while ((ch = GetCharPressed()) > 0) if (ch >= 32 && ch < 127 && s.size() < maxLen) s.push_back((char)ch);
        if ((IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) && !s.empty()) s.pop_back();
        if ((IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL)) && IsKeyPressed(KEY_V)) {
            const char* c = GetClipboardText();
            if (c) for (; *c; c++) if (*c >= 32 && *c < 127 && s.size() < maxLen) s.push_back(*c);
        }
    }
    string shown = s.empty() && activeField != id ? string(placeholder) : s;
    if (activeField == id && ((int)(GetTime() * 2) & 1)) shown += "_";
    // Indirizzi lunghi (tunnel): mostra la coda, che e' la parte che si sta scrivendo.
    while (shown.size() > 4 && MeasureText(shown.c_str(), 10) > r.width - 12)
        shown = "..." + shown.substr(shown[0] == '.' ? 4 : 1);
    txt(shown, (int)r.x + 6, (int)r.y + (int)(r.height - 10) / 2, 10, s.empty() && activeField != id ? Color{120, 120, 150, 255} : WHT);
}

// ------------------------------------------------------------ config + impostazioni
static void loadCfg() {
    std::ifstream f("dead_pixels.cfg");
    if (!f) return;
    string n;
    std::getline(f, n);
    n = sanitizeName(n);
    if (!n.empty()) cfgName = n;
    int a, b, c, d, e;
    if (f >> a >> b >> c >> d >> e) {
        cfgLook.hair = a % N_HAIR; cfgLook.hairCol = b % N_HAIRCOL; cfgLook.skin = c % N_SKIN; cfgLook.shirt = d % N_SHIRT; cfgLook.pants = e % N_PANTS;
    }
    int fs, inv, hints, vs;
    float sens, dist;
    if (f >> fs >> sens >> inv >> hints >> vs >> dist) {
        SET.fullscreen = fs != 0;
        SET.mouseSens = clampf(sens, 0.4f, 2.2f);
        SET.invertY = inv != 0;
        SET.showHints = hints != 0;
        SET.vsync = vs != 0;
        SET.camDist = clampf(dist, 0.75f, 1.35f);
        string relay;
        if (f >> relay) SET.relayAddr = relay;
        if (SET.relayAddr == "127.0.0.1:27016") SET.relayAddr.clear();  // vecchio default
    }
}
static void saveCfg() {
    std::ofstream f("dead_pixels.cfg");
    f << cfgName << "\n" << (int)cfgLook.hair << " " << (int)cfgLook.hairCol << " " << (int)cfgLook.skin << " " << (int)cfgLook.shirt << " " << (int)cfgLook.pants << "\n";
    f << (SET.fullscreen ? 1 : 0) << " " << SET.mouseSens << " " << (SET.invertY ? 1 : 0) << " "
      << (SET.showHints ? 1 : 0) << " " << (SET.vsync ? 1 : 0) << " " << SET.camDist << "\n";
    f << SET.relayAddr << "\n";
}

// ------------------------------------------------------------ sessione
static void leaveSession() {
    if (listenFd >= 0) { net::closeSock(listenFd); listenFd = -1; }
    for (int i = 1; i < MAX_PLAYERS; i++) P[i].peer.close();
    cpeer.close();
    relayPeer.close();
    relayMode = false; relayStage = 0; relayCode.clear();
    if (upnpState == 2) {
        uint16_t port = hostPort;
        std::thread([port] { net::upnpUnmapPort(port); }).detach();
    }
    upnpState = 0; upnpExtIP.clear();
    if (connecting && connFd >= 0) net::closeSock(connFd);
    connecting = false; connFd = -1;
    for (auto& p : P) { if (p.sheet.id) UnloadTexture(p.sheet); PlayerS fresh; p = fresh; }
    Z.clear(); D.clear(); parts.clear(); tracers.clear(); evOut.clear(); chatLog.clear(); bushWait.clear();
    CARS.clear(); crateLoot.clear(); crateUiId = -1; crateUiSlots.clear(); invOpen = false;
    isHost = false; gameStarted = false; gameOver = false; paused = false;
    craftOpen = false; chatOpen = false; tutorialOpen = false; tutorialStep = 0; tpPromptT = 0; activeField = -1; myId = 0;
}
static void newMenuWorld() {
    W.gen(gRng.next());
    W.buildMini();
    initCarsFromWorld();
    camX = W.spawnX; camZ = W.spawnZ;
}
static void toMenu(const string& msg) {
    leaveSession();
    scene = S_MENU;
    netStatus = msg;
    tod = 0.3f;
    newMenuWorld();
}
static bool startHosting() {
    leaveSession();
    isHost = true; myId = 0;
    W.gen(gRng.next());
    W.buildMini();
    initCarsFromWorld();
    PlayerS fresh;
    P[0] = fresh;
    P[0].used = true; P[0].st = 2; P[0].id = 0;
    P[0].name = sanitizeName(cfgName).empty() ? "Player" : sanitizeName(cfgName);
    P[0].look = cfgLook;
    tod = 0.3f;
    if (!SET.relayAddr.empty()) {
        // Stanza online sul server relay: codice breve, entra chiunque
        // da qualsiasi rete, senza port forwarding.
        if (SET.relayAddr.rfind("ws://", 0) == 0 || SET.relayAddr.rfind("wss://", 0) == 0) {
            relayPeer = net::Peer();
            if (!relayPeer.wsConnect(SET.relayAddr)) {
                isHost = false;
                netStatus = "Indirizzo server stanze non valido.";
                return false;
            }
            relayMode = true; relayStage = 1; connectT = GetTime();
            roomCode = "......";
            netStatus = "Connessione al server stanze (puo' volerci un minuto se si sta svegliando) ...";
            scene = S_LOBBY;
            return true;
        }
        string ip; uint16_t port = RELAY_PORT;
        net::parseHostPort(SET.relayAddr, ip, port);
        if (SET.relayAddr.find(':') == string::npos) port = RELAY_PORT;
        connFd = net::connectBegin(ip, port);
        if (connFd < 0) {
            isHost = false;
            netStatus = "Server stanze non raggiungibile (" + SET.relayAddr + ").";
            return false;
        }
        relayMode = true; relayStage = 1; connectT = GetTime();
        roomCode = "......";
        netStatus = "Connessione al server stanze ...";
        scene = S_LOBBY;
        return true;
    }
    for (int k = 0; k < 10; k++)
        if (net::listenOn((uint16_t)(DEFAULT_PORT + k), listenFd)) { hostPort = (uint16_t)(DEFAULT_PORT + k); break; }
    if (listenFd < 0) { isHost = false; netStatus = "Impossibile aprire una porta di rete."; return false; }
    // Il PC fa da server: prova ad aprire la porta sul router via UPnP,
    // cosi' il codice stanza vale anche su internet senza configurazioni.
    upnpState = 1;
    {
        uint16_t port = hostPort;
        std::thread([port] {
            string ip;
            bool ok = net::upnpMapPort(port, ip);
            upnpExtIP = ip;
            upnpErr = net::upnpLastError();
            upnpState = ok ? 2 : 3;
        }).detach();
    }
    scene = S_LOBBY;
    return true;
}
static void startJoin() {
    // Codice breve (6 caratteri): stanza online sul server relay.
    string code;
    for (char ch : joinTxt)
        if (isalnum((unsigned char)ch)) code.push_back((char)toupper((unsigned char)ch));
    if (code.size() == 6 && joinTxt.find('.') == string::npos) {
        if (SET.relayAddr.empty()) { netStatus = "Nessun server stanze impostato (Impostazioni)."; return; }
        string ip; uint16_t port = RELAY_PORT;
        net::parseHostPort(SET.relayAddr, ip, port);
        if (SET.relayAddr.find(':') == string::npos) port = RELAY_PORT;
        leaveSession();
        isHost = false;
        relayMode = true; relayStage = 1; relayCode = code;
        if (SET.relayAddr.rfind("ws://", 0) == 0 || SET.relayAddr.rfind("wss://", 0) == 0) {
            cpeer = net::Peer();
            if (!cpeer.wsConnect(SET.relayAddr)) {
                relayMode = false; relayStage = 0;
                netStatus = "Indirizzo server stanze non valido.";
                return;
            }
            connecting = true; connectT = GetTime();
            netStatus = "Connessione al server stanze (puo' volerci un minuto se si sta svegliando) ...";
            return;
        }
        connFd = net::connectBegin(ip, port);
        if (connFd < 0) {
            relayMode = false; relayStage = 0;
            netStatus = "Server stanze non raggiungibile (" + SET.relayAddr + ").";
            return;
        }
        connecting = true; connectT = GetTime();
        netStatus = "Connessione al server stanze ...";
        return;
    }
    string ip;
    uint16_t port = 0;
    bool ok = false;
    if (joinTxt.find('.') != string::npos) ok = net::parseHostPort(joinTxt, ip, port);
    else ok = net::decodeRoom(joinTxt, ip, port);
    if (!ok) { netStatus = "Codice o indirizzo non valido."; return; }
    leaveSession();
    isHost = false;
    connFd = net::connectBegin(ip, port);
    if (connFd < 0) { netStatus = "Impossibile avviare la connessione."; return; }
    connecting = true; connectT = GetTime();
    netStatus = "Connessione a " + ip + ":" + std::to_string(port) + " ...";
}

// ------------------------------------------------------------ schermate
static void drawBackdrop(float alpha) {
    DrawRectangleGradientV(0, 0, RW, RH, Color{10, 8, 30, (unsigned char)(alpha * 0.55f)},
                           Color{30, 10, 24, (unsigned char)alpha});
}
static void drawTitle() {
    float pulse = 0.5f + 0.5f * sinf((float)GetTime() * 2.f);
    txtC("DEAD PIXELS", RW / 2 + 3, 19, 44, Color{60, 0, 16, 255});
    txtC("DEAD PIXELS", RW / 2 + 1, 17, 44, Color{150, 24, 36, 255});
    txtC("DEAD PIXELS", RW / 2, 16, 44,
         Color{232, (unsigned char)(54 + 26 * pulse), 58, 255});
    txtC("Sopravvivi all'apocalisse zombie - co-op fino a 5 giocatori", RW / 2, 66, 10, Color{226, 226, 246, 255});
}
static void drawMenu() {
    drawBackdrop(150);
    drawTitle();
    Rectangle pr{RW / 2 - 112, 86, 224, 168};
    panel(pr);
    float bx = RW / 2 - 92;
    if (button(Rectangle{bx, 96, 184, 26}, "Crea stanza")) startHosting();
    if (button(Rectangle{bx, 128, 184, 26}, "Unisciti con codice")) { scene = S_JOIN; netStatus = ""; }
    if (button(Rectangle{bx, 160, 184, 26}, "Personaggio")) scene = S_CHAR;
    if (button(Rectangle{bx, 192, 88, 26}, "Impostazioni")) { settingsReturn = S_MENU; scene = S_SETTINGS; }
    if (button(Rectangle{bx + 96, 192, 88, 26}, "Esci")) quitReq = true;
    txtC("Giocatore: " + cfgName, RW / 2, 230, 10, Color{255, 240, 160, 255});
    if (!netStatus.empty()) txtC(netStatus, RW / 2, 246, 10, Color{255, 150, 100, 255});
    txt("F11 schermo intero", 6, RH - 14, 9, Color{170, 170, 200, 200});
}
static void drawSettings() {
    drawBackdrop(190);
    Rectangle pr{RW / 2 - 190, 20, 380, 226};
    panel(pr);
    txtC("IMPOSTAZIONI", RW / 2, 30, 18, Color{255, 230, 140, 255});
    static bool dirty = false;
    float x = pr.x + 22, w = pr.width - 44;
    if (toggleRow(Rectangle{x, 66, w, 20}, "Schermo intero (F11)", SET.fullscreen)) {
        applyWindowSettings(); dirty = true;
    }
    if (sliderRow(Rectangle{x, 90, w, 20}, "Sensibilita' mouse", SET.mouseSens, 0.4f, 2.2f)) dirty = true;
    if (toggleRow(Rectangle{x, 114, w, 20}, "Inverti asse Y", SET.invertY)) dirty = true;
    if (sliderRow(Rectangle{x, 138, w, 20}, "Distanza camera", SET.camDist, 0.75f, 1.35f)) dirty = true;
    if (toggleRow(Rectangle{x, 162, w, 20}, "Suggerimenti a schermo", SET.showHints)) dirty = true;
    if (toggleRow(Rectangle{x, 186, w, 20}, "VSync", SET.vsync)) {
        applyWindowSettings(); dirty = true;
    }
    txt("Server stanze:", x, 214, 11, WHT);
    textField(4, Rectangle{x + 104, 210, w - 104, 20}, SET.relayAddr, 120, "vuoto = il tuo PC fa da server");
    if (!mDown && dirty) { saveCfg(); dirty = false; }
    if (button(Rectangle{RW / 2 - 60, 246, 120, 22}, "Indietro") || IsKeyPressed(KEY_ESCAPE)) {
        saveCfg();
        scene = settingsReturn == S_GAME ? S_GAME : S_MENU;
    }
}
static void drawCharScreen() {
    static PlayerS prev;
    drawBackdrop(200);
    Rectangle pr{36, 30, 408, 216};
    panel(pr);
    txtC("PERSONAGGIO", RW / 2, 40, 20, Color{255, 230, 140, 255});
    prev.look = cfgLook;
    Texture2D sh = sheetOf(prev);
    int fr = ((int)(GetTime() * 2.5) % 4);
    int frame = fr == 1 ? 1 : (fr == 3 ? 2 : 0);
    int row = ((int)(GetTime() / 2.5) % 3);
    Rectangle src{(float)(frame * 16), (float)(row * 24), 16, 24};
    DrawRectangleRounded(Rectangle{58, 74, 104, 140}, 0.06f, 6, Color{36, 64, 44, 255});
    DrawRectangleRoundedLines(Rectangle{58, 74, 104, 140}, 0.06f, 6, Color{150, 130, 210, 255});
    DrawTexturePro(sh, src, Rectangle{78, 92, 64, 96}, Vector2{0, 0}, 0, WHT);
    txt("Nome", 196, 76, 11, WHT);
    string nm = cfgName;
    textField(1, Rectangle{196, 90, 150, 20}, nm, 12, "Nome");
    cfgName = nm;
    const char* lab[5] = {"Capelli", "Colore capelli", "Pelle", "Maglia", "Pantaloni"};
    uint8_t* f[5] = {&cfgLook.hair, &cfgLook.hairCol, &cfgLook.skin, &cfgLook.shirt, &cfgLook.pants};
    int n[5] = {N_HAIR, N_HAIRCOL, N_SKIN, N_SHIRT, N_PANTS};
    for (int i = 0; i < 5; i++) {
        int y = 122 + i * 22;
        txt(lab[i], 196, y + 4, 11, WHT);
        if (button(Rectangle{316, (float)y, 22, 19}, "<")) *f[i] = (uint8_t)((*f[i] + n[i] - 1) % n[i]);
        txtC(std::to_string(*f[i] + 1) + "/" + std::to_string(n[i]), 356, y + 4, 11, WHT);
        if (button(Rectangle{376, (float)y, 22, 19}, ">")) *f[i] = (uint8_t)((*f[i] + 1) % n[i]);
    }
    if (button(Rectangle{RW / 2 - 70, 250, 140, 22}, "Salva e torna")) {
        if (sanitizeName(cfgName).empty()) cfgName = "Survivor";
        cfgName = sanitizeName(cfgName);
        saveCfg();
        scene = S_MENU;
        activeField = -1;
    }
}
static void drawJoin() {
    drawBackdrop(200);
    Rectangle pr{RW / 2 - 170, 52, 340, 150};
    panel(pr);
    txtC("UNISCITI A UNA STANZA", RW / 2, 64, 18, Color{255, 230, 140, 255});
    txtC("Codice stanza online (6 caratteri, es. K7PX2Q)", RW / 2, 94, 10, WHT);
    textField(2, Rectangle{RW / 2 - 120, 112, 240, 24}, joinTxt, 120, "Codice stanza");
    bool busy = connecting;
    if (button(Rectangle{RW / 2 - 120, 148, 116, 26}, "Connetti", !busy && !joinTxt.empty())) startJoin();
    if (button(Rectangle{RW / 2 + 4, 148, 116, 26}, busy ? "Annulla" : "Indietro")) {
        if (busy) { net::closeSock(connFd); connFd = -1; connecting = false; netStatus = ""; }
        else scene = S_MENU;
    }
    if (!netStatus.empty()) txtC(netStatus, RW / 2, 214, 10, Color{255, 190, 120, 255});
}
static void drawLobby() {
    drawBackdrop(190);
    txtC("LOBBY", RW / 2, 6, 20, Color{255, 230, 140, 255});
    int x0 = 218;
    if (isHost) {
        panel(Rectangle{4, 24, 202, 196});
        txt("Clicca la mappa per lo SPAWN", 14, 30, 10, Color{255, 240, 160, 255});
        DrawTexture(W.mini, 14, 44, WHT);
        DrawRectangleLines(13, 43, MAPW + 2, MAPH + 2, Color{150, 130, 210, 255});
        Rectangle mr{14, 44, (float)MAPW, (float)MAPH};
        if (mClick && hover(mr)) {
            int tx = (int)(mouseR.x - 14), tz = (int)(mouseR.y - 44);
            if (W.validSpawn(tx, tz)) { W.spawnX = tx + 0.5f; W.spawnZ = tz + 0.5f; }
        }
        int sx = 14 + (int)W.spawnX, sy = 44 + (int)W.spawnZ;
        DrawRectangle(sx - 3, sy - 3, 7, 7, Color{0, 0, 0, 255});
        DrawRectangle(sx - 2, sy - 2, 5, 5, Color{255, 60, 60, 255});
        panel(Rectangle{212, 24, 262, 196});
        txt("CODICE STANZA", x0 + 6, 32, 10, WHT);
        if (relayMode) {
            txt(relayStage >= 3 ? relayCode : "......", x0 + 6, 44, 30, Color{120, 255, 160, 255});
            txt("Dai questo codice ai tuoi amici:", x0 + 6, 86, 10, WHT);
            txt("entrano da 'Unisciti con codice',", x0 + 6, 99, 10, Color{190, 240, 255, 255});
            txt("da qualsiasi rete. Niente porte", x0 + 6, 112, 10, Color{190, 240, 255, 255});
            txt("da aprire sul router.", x0 + 6, 125, 10, Color{190, 240, 255, 255});
        } else {
            string ip = lanIP;
            if (upnpState == 2 && !upnpExtIP.empty()) ip = upnpExtIP;
            if (!hostIPtxt.empty()) {
                string ipTmp; uint16_t pp;
                if (net::parseHostPort(hostIPtxt, ipTmp, pp)) ip = ipTmp;
            }
            roomCode = net::encodeRoom(ip, hostPort);
            txt(roomCode, x0 + 6, 44, 22, Color{120, 255, 160, 255});
            txt("(" + ip + ":" + std::to_string(hostPort) + ")", x0 + 6, 70, 10, Color{170, 170, 200, 255});
            if (upnpState == 1)
                txt("Apertura porta sul router (UPnP)...", x0 + 6, 86, 10, Color{255, 240, 160, 255});
            else if (upnpState == 2) {
                txt("Porta aperta via UPnP:", x0 + 6, 86, 10, Color{120, 255, 160, 255});
                txt("il codice vale su internet.", x0 + 6, 99, 10, Color{190, 240, 255, 255});
            } else {
                txt("UPnP non riuscito: codice solo", x0 + 6, 86, 10, Color{255, 190, 120, 255});
                txt("per la rete di casa.", x0 + 6, 99, 10, Color{190, 240, 255, 255});
                if (!upnpErr.empty())
                    txt(upnpErr, x0 + 6, 112, 9, Color{255, 160, 140, 255});
            }
            txt("IP pubblico manuale (opzionale):", x0 + 6, 124, 9, Color{150, 150, 180, 255});
            textField(3, Rectangle{(float)x0 + 6, 134, 160, 16}, hostIPtxt, 21, "vuoto = automatico");
        }
    } else {
        panel(Rectangle{RW / 2 - 170, 70, 340, 90});
        txtC("In attesa che l'host avvii la partita...", RW / 2, 104, 11, Color{255, 240, 160, 255});
    }
    int y = isHost ? 152 : 176;
    int px = isHost ? x0 + 6 : RW / 2 - 70;
    txt("Giocatori (" + std::to_string([] { int c = 0; for (auto& p : P) if (p.used && p.st == 2) c++; return c; }()) + "/5):", px, y, 11, WHT);
    int k = 0;
    for (auto& p : P)
        if (p.used && p.st == 2) txt(string("- ") + p.name + (p.id == 0 ? "  (owner)" : ""), px + 6, y + 15 + 12 * k++, 10, Color{190, 240, 255, 255});
    if (isHost) {
        if (button(Rectangle{14, 228, 110, 26}, "Nuova mappa")) { W.gen(gRng.next()); W.buildMini(); initCarsFromWorld(); }
        if (button(Rectangle{132, 228, 150, 26}, "AVVIA PARTITA")) startGame();
        if (button(Rectangle{290, 228, 110, 26}, "Annulla")) toMenu("");
    } else if (button(Rectangle{RW / 2 - 60, 228, 120, 26}, "Esci")) toMenu("");
    if (!netStatus.empty()) txt(netStatus, 10, RH - 12, 10, Color{255, 190, 120, 255});
}
static void drawPause() {
    drawBackdrop(190);
    Rectangle pr{RW / 2 - 110, 56, 220, 164};
    panel(pr);
    txtC("PAUSA", RW / 2, 66, 22, Color{255, 230, 140, 255});
    txtC("il gioco continua per gli altri", RW / 2, 92, 9, Color{200, 200, 220, 255});
    if (button(Rectangle{RW / 2 - 84, 108, 168, 26}, "Riprendi")) paused = false;
    if (button(Rectangle{RW / 2 - 84, 140, 168, 26}, "Impostazioni")) { settingsReturn = S_GAME; scene = S_SETTINGS; }
    if (button(Rectangle{RW / 2 - 84, 172, 168, 26}, isHost ? "Chiudi stanza" : "Abbandona")) toMenu("");
    if (isHost) txtC("Codice stanza: " + roomCode, RW / 2, 228, 10, Color{120, 255, 160, 255});
}
static void drawOver() {
    drawBackdrop(220);
    Rectangle pr{RW / 2 - 170, 52, 340, 150};
    panel(pr);
    txtC("GAME OVER", RW / 2, 66, 38, Color{230, 50, 50, 255});
    txtC("Il vostro gruppo e' sopravvissuto " + std::to_string(goDays) + (goDays == 1 ? " giorno" : " giorni"), RW / 2, 118, 11, Color{255, 240, 160, 255});
    txtC("Zombie uccisi in totale: " + std::to_string(goKills), RW / 2, 136, 11, WHT);
    if (button(Rectangle{RW / 2 - 80, 158, 160, 26}, "Torna al menu")) toMenu("");
}
