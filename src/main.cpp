// DEAD PIXELS - survival co-op 3D in terza persona, stile 16 bit (C++17 + raylib)
#include <ctime>

#include "menus.hpp"

int main() {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
    InitWindow(1440, 810, "DEAD PIXELS - Zombie Survival Co-op");
    SetWindowMinSize(480, 270);
    SetExitKey(KEY_NULL);
    // Niente SetTargetFPS insieme al VSYNC: il doppio limite alternava frame
    // da 16 e 33 ms e la visuale sembrava vibrare anche da fermi.
    net::init();
    gRng = Rng((uint64_t)time(nullptr));
    loadCfg();
    applyWindowSettings();  // fullscreen/vsync salvati
    art::init();
    rtScene = LoadRenderTexture(RW, RH);
    rtDark = LoadRenderTexture(RW, RH);
    rtFinal = LoadRenderTexture(RW, RH);
    SetTextureFilter(rtScene.texture, TEXTURE_FILTER_POINT);
    SetTextureFilter(rtDark.texture, TEXTURE_FILTER_POINT);
    SetTextureFilter(rtFinal.texture, TEXTURE_FILTER_POINT);
    lanIP = net::localIP();
    tod = 0.3f;
    newMenuWorld();
    setupCamera(camX, camZ);
    Scene cameraScene = scene;

    while (!WindowShouldClose() && !quitReq) {
        float dt = std::min(GetFrameTime(), 0.05f);
        float tm = (float)GetTime();
        // Svuota i caratteri digitati solo quando nessun campo di testo e'
        // attivo. Prima la coda veniva svuotata DOPO EndDrawing(), cioe'
        // subito dopo che raylib l'aveva riempita con PollInputEvents():
        // nomi, codici stanza e chat/comandi non ricevevano mai le lettere.
        if (!chatOpen && activeField < 0) while (GetCharPressed() > 0) {}
        if (IsKeyPressed(KEY_F11)) {
            SET.fullscreen = !SET.fullscreen;
            applyWindowSettings();
            saveCfg();
        }
        updateMouse();

        // ---- logica
        if (scene == S_GAME) gameUpdate(dt);
        else {
            if (isHost) hostNetPump(); else clientNetPump();
            updateParts(dt);
        }

        // Reinizializza l'orbita quando una nuova partita passa alla scena di gioco.
        if (scene == S_GAME && cameraScene != S_GAME) cameraReady = false;
        cameraScene = scene;

        // ---- camera
        float tx, tz;
        if (scene == S_GAME || scene == S_OVER) {
            PlayerS* f = &P[myId];
            if (!f->alive) for (auto& p : P) if (p.used && p.st == 2 && p.alive) { f = &p; break; }
            tx = f->rx; tz = f->rz;
            if (hypotf(tx - camX, tz - camZ) > 1.6f) {
                // Teletrasporto / entrata in casa / respawn: aggancia subito,
                // altrimenti la camera attraversa i muri inseguendo il giocatore.
                camX = tx; camZ = tz; camDistSmooth = -1.f;
            } else {
                // Inseguimento esponenziale indipendente dal frame-rate.
                float k = 1.f - expf(-(f->inCar != -1 ? 16.f : 10.f) * dt);
                camX += (tx - camX) * k; camZ += (tz - camZ) * k;
            }
        } else {
            camX = W.spawnX + cosf(tm * 0.12f) * 9.f;
            camZ = W.spawnZ + sinf(tm * 0.12f) * 5.f;
        }
        renderWorld(camX, camZ, tm, dt);

        // ---- composizione + UI sul target a bassa risoluzione
        BeginTextureMode(rtFinal);
        ClearBackground(BLACK);
        compositeWorld();
        switch (scene) {
            case S_MENU: drawMenu(); break;
            case S_CHAR: drawCharScreen(); break;
            case S_JOIN: drawJoin(); break;
            case S_LOBBY: drawLobby(); break;
            case S_GAME:
                drawOverlay();
                drawHud();
                if (paused) drawPause();
                break;
            case S_OVER: drawOver(); break;
            case S_SETTINGS:
                if (settingsReturn == S_GAME) { drawOverlay(); drawHud(); }
                drawSettings();
                break;
        }
        EndTextureMode();

        BeginDrawing();
        ClearBackground(BLACK);
        int ww = GetScreenWidth(), wh = GetScreenHeight();
        float sc = std::min(ww / (float)RW, wh / (float)RH);
        Rectangle dst{(ww - RW * sc) / 2, (wh - RH * sc) / 2, RW * sc, RH * sc};
        DrawTexturePro(rtFinal.texture, Rectangle{0, 0, (float)RW, -(float)RH}, dst, Vector2{0, 0}, 0, WHT);
        EndDrawing();
        // Modalita' cursore (vedi applyCursorMode): catturato per il
        // mouse-look, libero ma nascosto per l'interfaccia in partita
        // (si vede solo il puntatore del gioco), di sistema nei menu.
        // Se la finestra perde il focus si rilascia; al ritorno si ricattura.
        bool wantCapture = scene == S_GAME && cameraMouseLock && !chatOpen && !paused &&
                           !tutorialOpen && !craftOpen && !invOpen && crateUiId < 0 &&
                           P[myId].alive && IsWindowFocused();
        applyCursorMode(wantCapture ? CM_CAPTURED
                        : scene == S_GAME ? CM_FREE_HIDDEN : CM_OS);
    }
    leaveSession();
    CloseWindow();
    net::shutdown();
    return 0;
}
