#pragma once
// Simulazione autoritativa (gira sull'host) + rete lato host.
#include "state.hpp"

// ------------------------------------------------------------ movimento (host e client)
static void stepMove(PlayerS& p, const Input& in, float dt) {
    if (p.inCar >= 0) { p.moving = false; p.rx = p.x; p.rz = p.z; return; }
    float len = hypotf(in.mx, in.mz);
    p.moving = len > 0.1f;
    float sp = WALK_SPEED;
    if (in.aiming) sp *= 0.55f;  // mirando col fucile ci si muove piano
    bool spr = in.sprint && p.moving && p.stam > 0 && !p.exhaust && !in.aiming;
    if (spr) { sp = SPRINT_SPEED; p.stam -= 22 * dt; if (p.stam <= 0) { p.stam = 0; p.exhaust = true; } }
    else { p.stam = std::min(100.f, p.stam + (p.moving ? 9.f : 18.f) * dt); if (p.exhaust && p.stam > 25) p.exhaust = false; }
    if (p.hunger < 15) sp *= 0.8f;
    if (p.moving) {
        moveEnt(p.x, p.z, in.mx / len * sp * dt, in.mz / len * sp * dt, 0.28f);
        p.anim += dt * (spr ? 1.3f : 1.f);
    }
    p.aim = in.aim;
    p.rx = p.x; p.rz = p.z;
}

// ------------------------------------------------------------ morte / game over
static void checkGameOver() {
    if (gameOver || !gameStarted) return;
    int kills = 0;
    for (auto& p : P) { if (p.used && p.st == 2 && p.alive) return; if (p.used) kills += p.kills; }
    gameOver = true; goDays = day; goKills = kills;
    net::W w; w.u8(M_GAMEOVER).u16(day).u16(kills);
    for (int i = 1; i < MAX_PLAYERS; i++) if (P[i].used && P[i].st == 2) sendToPlayer(i, w.b);
    scene = S_OVER;
}
static void die(PlayerS& p) {
    if (p.inCar >= 0) {
        auto it = CARS.find(p.inCar);
        if (it != CARS.end() && it->second.driver == p.id) it->second.driver = -1;
        p.inCar = -1;
    }
    p.openCrate = -1;
    p.alive = false; p.hp = 0;
    for (auto& s : p.inv) { if (s.item) spawnDrop(s.item, s.n, p.x + rf(-0.6f, 0.6f), p.z + rf(-0.6f, 0.6f)); s = Slot(); }
    p.invDirty = true;
    sendText(-1, 1, p.name + " e' morto! Tornera' all'alba.");
    emit(Ev{EV_BLOOD, p.x, p.z, 0, 0});
    checkGameOver();
}
static void hurtPlayer(PlayerS& p, float dmg, bool fx = true) {
    if (!p.alive) return;
    if (p.inCar >= 0) dmg *= 0.35f;  // la carrozzeria protegge
    p.hp -= dmg;
    if (fx) emit(Ev{EV_HURTP, (float)p.id, 0, 0, 0});
    if (p.hp <= 0) die(p);
}

// ------------------------------------------------------------ zombie
static const float ZHP[3] = {55, 32, 220}, ZSPD[3] = {1.35f, 2.9f, 1.05f}, ZDMG[3] = {9, 7, 20}, ZCD[3] = {1.0f, 0.8f, 1.4f};

static void spawnZombie(float x, float z, int kind) {
    Zombie zb;
    zb.id = nextZid++;
    if (nextZid > 60000) nextZid = 1;
    zb.kind = kind; zb.x = zb.tx = x; zb.z = zb.tz = z;
    zb.maxhp = zb.hp = ZHP[kind] * (1.f + 0.05f * (day - 1));
    zb.wanderT = rf(0, 3);
    Z[zb.id] = zb;
}
static void hurtZombie(Zombie& z, float dmg, PlayerS& by, float kx, float kz) {
    z.hp -= dmg; z.hurt = 0.15f; z.kbx = kx * 3.5f; z.kbz = kz * 3.5f;
    emit(Ev{EV_BLOOD, z.x, z.z, 0, 0});
    z.noiseT = 6; z.nx = by.x; z.nz = by.z;
    if (z.hp <= 0 && !z.dead) {
        z.dead = true; by.kills++;
        float r = gRng.f();
        if (r < 0.12f) spawnDrop(I_CLOTH, 1, z.x, z.z);
        else if (r < 0.20f) spawnDrop(I_SCRAP, 1, z.x, z.z);
        else if (r < 0.24f) spawnDrop(I_CAN, 1, z.x, z.z);
    }
}
static void alertZombies(float x, float z, float radius) {
    for (auto& kv : Z)
        if (hypotf(kv.second.x - x, kv.second.z - z) < radius) { kv.second.noiseT = 8; kv.second.nx = x; kv.second.nz = z; }
}

// ------------------------------------------------------------ azioni dei giocatori
static void consume(Slot& s) { if (--s.n == 0) s.item = 0; }

static void doAttack(PlayerS& p) {
    const Slot& s = p.inv[p.sel];
    const ItemDef& d = itemDef(s.item);
    float ax = cosf(p.aim), az = sinf(p.aim);
    if (d.kind == K_GUN) {
        if (invCount(p, I_AMMO) < 1) { p.atkCd = 0.8f; sendText(p.id, 3, "Munizioni esaurite!"); return; }
        invTake(p, I_AMMO, 1);
        p.atkCd = d.cd;
        bool sg = s.item == I_SHOTGUN;
        int pellets = sg ? 6 : 1;
        // Col Fucile in mira (tasto destro) il colpo e' quasi perfettamente
        // dritto; sparando "a braccio" resta la dispersione normale.
        float spread = sg ? 0.16f : (s.item == I_RIFLE && p.aiming ? 0.004f : 0.03f);
        for (int k = 0; k < pellets; k++) {
            float a = p.aim + rf(-spread, spread), dx = cosf(a), dz = sinf(a);
            float ex = p.x, ez = p.z;
            Zombie* hit = nullptr;
            for (float t = 0.4f; t < d.reach && !hit; t += 0.2f) {
                ex = p.x + dx * t; ez = p.z + dz * t;
                int o = W.objAt((int)floorf(ex), (int)floorf(ez));
                if (o >= 0) {
                    uint8_t ty = W.objs[o].type;
                    if (ty == O_TREE || ty == O_ROCK || ty == O_CRATE || ty == O_WALL ||
                        (ty == O_HOUSE && W.solid((int)floorf(ex), (int)floorf(ez)))) break;
                }
                for (auto& kv : Z)
                    if (!kv.second.dead && hypotf(kv.second.x - ex, kv.second.z - ez) < 0.5f) { hit = &kv.second; break; }
            }
            emit(Ev{EV_SHOT, p.x + dx * 0.5f, p.z + dz * 0.5f, ex, ez});
            if (hit) hurtZombie(*hit, d.dmg, p, dx, dz);
        }
        alertZombies(p.x, p.z, 26);
        return;
    }
    bool melee = d.kind == K_MELEE;
    float reach = melee ? d.reach : 1.0f, dmg = melee ? d.dmg : 7.f;
    p.atkCd = melee ? d.cd : 0.5f;
    bool axe = s.item == I_AXE;
    float ang = fmodf(p.aim + PI2 * 4, PI2);
    emit(Ev{EV_SWING, p.x, p.z, ang, 0});
    int hits = 0;
    for (auto& kv : Z) {
        Zombie& z = kv.second;
        if (z.dead) continue;
        float dx = z.x - p.x, dz = z.z - p.z, dist = hypotf(dx, dz);
        if (dist > reach + 0.45f) continue;
        float dot = (dx * ax + dz * az) / std::max(dist, 0.01f);
        if (dot < 0.3f && dist > 0.6f) continue;
        hurtZombie(z, dmg, p, ax, az);
        if (++hits >= 3) break;
    }
    if (hits) return;
    for (float t = 0.5f; t <= reach + 0.6f; t += 0.25f) {
        int o = W.objAt((int)floorf(p.x + ax * t), (int)floorf(p.z + az * t));
        if (o < 0) continue;
        Obj& ob = W.objs[o];
        if (ob.type != O_TREE && ob.type != O_ROCK) continue;
        ob.hp = (int16_t)(ob.hp - (ob.type == O_TREE ? (axe ? 3 : 1) : (axe ? 2 : 1)));
        emit(Ev{EV_CHOP, ob.x + 0.5f, ob.y + 0.5f, 0, 0});
        W.touch(o);
        if (ob.hp <= 0) {
            float cx = ob.x + 0.5f, cz = ob.y + 0.5f;
            if (ob.type == O_TREE) spawnDrop(I_WOOD, gRng.r(3, 4), cx, cz);
            else { spawnDrop(I_STONE, gRng.r(2, 3), cx, cz); if (gRng.f() < 0.2f) spawnDrop(I_SCRAP, 1, cx + 0.2f, cz); }
            W.kill(o);
        }
        break;
    }
}

struct LootE { uint8_t item; int w, lo, hi; };
static const LootE LOOT_TABLE[] = {{I_SCRAP, 26, 1, 3}, {I_CLOTH, 20, 1, 2}, {I_CAN, 13, 1, 1}, {I_BANDAGE, 8, 1, 1}, {I_AMMO, 10, 3, 7},
                                   {I_WOOD, 8, 2, 4}, {I_STONE, 4, 1, 3}, {I_BERRY, 5, 2, 4}, {I_BAT, 3, 1, 1}, {I_AXE, 2, 1, 1},
                                   {I_SPEAR, 2, 1, 1}, {I_PISTOL, 2, 1, 1}, {I_SHOTGUN, 1, 1, 1}, {I_RIFLE, 2, 1, 1}};
static Slot lootRollOne() {
    int total = 0;
    for (auto& e : LOOT_TABLE) total += e.w;
    int x = gRng.i(total);
    for (auto& e : LOOT_TABLE) {
        if (x < e.w) return Slot{e.item, (uint8_t)gRng.r(e.lo, e.hi)};
        x -= e.w;
    }
    return Slot{I_SCRAP, 1};
}
static void lootRolls(PlayerS& p, int rolls, const char* where) {
    int total = 0;
    for (auto& e : LOOT_TABLE) total += e.w;
    string msg = string(where) + ": ";
    for (int r = 0; r < rolls; r++) {
        int x = gRng.i(total);
        for (auto& e : LOOT_TABLE) {
            if (x < e.w) {
                int n = gRng.r(e.lo, e.hi);
                giveOrDrop(p, e.item, n);
                msg += string(itemDef(e.item).name) + " x" + std::to_string(n) + (r + 1 < rolls ? ", " : "");
                break;
            }
            x -= e.w;
        }
    }
    sendText(p.id, 1, msg);
}

// ------------------------------------------------------------ casse: contenuto e menu
// Il contenuto si genera alla prima apertura e resta finche' non prendi
// tutto: puoi scegliere cosa prendere e lasciare il resto per dopo.
static void sendCrateUi(PlayerS& p) {
    if (p.id == 0) {
        crateUiId = p.openCrate;
        crateUiSlots.clear();
        if (p.openCrate >= 0) {
            auto it = crateLoot.find(p.openCrate);
            if (it != crateLoot.end()) crateUiSlots = it->second;
        }
        return;
    }
    if (!canSendPlayer(p.id)) return;
    net::W w; w.u8(M_CRATELOOT);
    if (p.openCrate < 0) { w.u16(0xFFFF).u8(0); }
    else {
        auto it = crateLoot.find(p.openCrate);
        w.u16((unsigned)p.openCrate).u8(it == crateLoot.end() ? 0 : (unsigned)it->second.size());
        if (it != crateLoot.end())
            for (auto& sl : it->second) w.u8(sl.item).u8(sl.n);
    }
    sendToPlayer(p.id, w.b);
}
static void openCrate(PlayerS& p, int id) {
    for (auto& q : P)
        if (q.used && q.id != p.id && q.openCrate == id) {
            sendText(p.id, 3, "Un compagno sta gia' guardando in questa cassa.");
            return;
        }
    if (!crateLoot.count(id)) {
        vector<Slot> loot;
        int rolls = gRng.r(3, 5);
        for (int r = 0; r < rolls; r++) {
            Slot sl = lootRollOne();
            bool merged = false;
            for (auto& e : loot) if (e.item == sl.item) { e.n = (uint8_t)std::min(99, e.n + sl.n); merged = true; }
            if (!merged) loot.push_back(sl);
        }
        // Chiavi auto: casuali nelle casse, ma garantite entro poche casse
        // cosi' le auto non restano inutilizzabili per sfortuna.
        if (cratesSinceKey >= 4 || gRng.f() < 0.32f) {
            loot.push_back(Slot{I_CARKEY, 1});
            cratesSinceKey = 0;
        } else cratesSinceKey++;
        crateLoot[id] = loot;
    }
    p.openCrate = id;
    sendCrateUi(p);
}
static void closeCrate(PlayerS& p) {
    p.openCrate = -1;
    sendCrateUi(p);
}
static void takeFromCrate(PlayerS& p, int idx) {  // idx -1 = prendi tutto
    if (p.openCrate < 0) return;
    auto it = crateLoot.find(p.openCrate);
    if (it == crateLoot.end()) { closeCrate(p); return; }
    vector<Slot>& loot = it->second;
    for (int i = (int)loot.size() - 1; i >= 0; i--) {
        if (idx >= 0 && i != idx) continue;
        int left = invGive(p, loot[i].item, loot[i].n);
        if (left <= 0) loot.erase(loot.begin() + i);
        else loot[i].n = (uint8_t)left;  // inventario pieno: resta nella cassa
    }
    p.invDirty = true;
    if (loot.empty()) {
        int id = p.openCrate;
        crateLoot.erase(it);
        if (id >= 0 && id < (int)W.objs.size() && W.objs[id].type == O_CRATE) W.kill(id);
        closeCrate(p);
    } else sendCrateUi(p);
}

// ------------------------------------------------------------ auto
static void syncPlayerPosition(PlayerS& p);
static void initCarsFromWorld() {
    CARS.clear();
    int id = 1;
    for (auto& cs : W.carSpawns) {
        Car c;
        c.id = id++; c.x = c.tx = cs.x; c.z = c.tz = cs.z;
        c.angle = cs.angle; c.color = cs.color;
        CARS[c.id] = c;
    }
    for (auto& p : P) p.inCar = -1;
}
static void exitCar(PlayerS& p) {
    auto it = CARS.find(p.inCar);
    if (it != CARS.end()) {
        Car& c = it->second;
        if (c.driver == p.id) c.driver = -1;
        float side = c.angle + PI2 / 4.f;
        p.x = p.tx = p.rx = c.x + cosf(side) * 1.35f;
        p.z = p.tz = p.rz = c.z + sinf(side) * 1.35f;
        freeSpotNear(p.x, p.z);
        p.rx = p.tx = p.x; p.rz = p.tz = p.z;
    }
    p.inCar = -1;
    p.posLock = 0.4f;
    syncPlayerPosition(p);
}
static void enterCar(PlayerS& p, int carId) {
    auto it = CARS.find(carId);
    if (it == CARS.end()) return;
    Car& c = it->second;
    if (c.driver >= 0) { sendText(p.id, 3, "Auto gia' occupata."); return; }
    if (c.hp <= 0) { sendText(p.id, 3, "Auto distrutta: riparala con R (2 rottami)."); return; }
    if (!c.unlocked) {
        if (!invTake(p, I_CARKEY, 1)) {
            sendText(p.id, 3, "Auto chiusa: servono le chiavi (si trovano nelle casse).");
            return;
        }
        c.unlocked = true;
        p.invDirty = true;
        sendText(p.id, 1, "Hai sbloccato l'auto con le chiavi!");
    }
    c.driver = p.id;
    p.inCar = carId;
    p.x = p.tx = p.rx = c.x; p.z = p.tz = p.rz = c.z;
    p.aim = c.angle;
    sendText(p.id, 0, "W/S gas/freno, A/D sterzo, SHIFT turbo, E scendi.");
}
static void updateCars(float dt) {
    for (auto& kv : CARS) {
        Car& c = kv.second;
        PlayerS* drv = nullptr;
        if (c.driver >= 0 && c.driver < MAX_PLAYERS) {
            PlayerS& q = P[c.driver];
            if (q.used && q.alive && q.inCar == c.id) drv = &q;
            else c.driver = -1;
        }
        c.crashCd -= dt;
        if (drv && c.hp > 0) {
            float maxF = drv->driveBoost ? 14.f : 11.f;
            if (drv->driveBrake) {
                float dec = 16.f * dt;
                c.speed = c.speed > 0 ? std::max(0.f, c.speed - dec) : std::min(0.f, c.speed + dec);
            } else if (drv->driveThrottle != 0.f) {
                c.speed += drv->driveThrottle * (drv->driveBoost ? 10.f : 7.5f) * dt;
            } else c.speed *= expf(-0.8f * dt);
            c.speed = clampf(c.speed, -4.5f, maxF);
            if (fabsf(c.speed) > 0.15f)
                c.angle += drv->driveSteer * clampf(c.speed / 4.5f, -1.f, 1.f) * 1.5f * dt;
        } else {
            c.speed *= expf(-1.2f * dt);
            if (fabsf(c.speed) < 0.02f) c.speed = 0;
        }
        if (c.speed != 0.f) {
            float nx = c.x + cosf(c.angle) * c.speed * dt;
            float nz = c.z + sinf(c.angle) * c.speed * dt;
            bool moved = false, scraped = false;
            if (!blockedAt(nx, nz, 0.55f)) { c.x = nx; c.z = nz; moved = true; }
            else if (fabsf(cosf(c.angle)) > 0.05f && !blockedAt(nx, c.z, 0.55f)) {
                c.x = nx; moved = true; scraped = true;
            } else if (fabsf(sinf(c.angle)) > 0.05f && !blockedAt(c.x, nz, 0.55f)) {
                c.z = nz; moved = true; scraped = true;
            }
            if (scraped && fabsf(c.speed) > 4.f && c.crashCd <= 0) {
                c.hp = std::max(0.f, c.hp - (fabsf(c.speed) - 4.f) * 1.5f);
                c.crashCd = 0.6f;
                c.speed *= 0.75f;
            }
            if (!moved) {
                // Urto: danno proporzionale alla velocita' d'impatto.
                // Piano piano l'auto si rompe; a 0 il motore muore.
                if (fabsf(c.speed) > 2.f && c.crashCd <= 0) {
                    c.hp = std::max(0.f, c.hp - (fabsf(c.speed) - 2.f) * 4.f);
                    c.crashCd = 0.6f;
                    if (drv) {
                        emit(Ev{EV_CHOP, c.x, c.z, 0, 0});
                        if (c.hp <= 0) sendText(drv->id, 3, "Auto distrutta! Riparala con R (2 rottami).");
                        else if (c.hp < 35) sendText(drv->id, 3, "Auto quasi distrutta!");
                    }
                }
                c.speed = 0;
            }
            // Investire zombie ad alta velocita'
            if (drv && fabsf(c.speed) > 2.5f)
                for (auto& zk : Z) {
                    Zombie& z = zk.second;
                    if (z.dead || z.hurt > 0.05f) continue;
                    if (hypotf(z.x - c.x, z.z - c.z) < 1.15f) {
                        hurtZombie(z, 35.f + fabsf(c.speed) * 4.f, *drv, cosf(c.angle), sinf(c.angle));
                        c.hp = std::max(0.f, c.hp - 1.5f);  // anche investire logora
                        c.speed *= 0.9f;
                    }
                }
        }
        c.tx = c.x; c.tz = c.z;
        if (drv) {
            drv->x = drv->tx = drv->rx = c.x;
            drv->z = drv->tz = drv->rz = c.z;
            drv->aim = c.angle;
            drv->moving = fabsf(c.speed) > 0.5f;
        }
    }
}

static void syncPlayerPosition(PlayerS& p) {
    p.posLock = 0.5f;
    if (p.id != 0 && canSendPlayer(p.id)) {
        net::W w;
        w.u8(M_SETPOS).u16((unsigned)(p.x * 100)).u16((unsigned)(p.z * 100));
        sendToPlayer(p.id, w.b);
    }
}

static int houseContaining(float x, float z) {
    for (int i = 0; i < (int)W.objs.size(); i++) {
        const Obj& h = W.objs[i];
        if (h.type != O_HOUSE) continue;
        if (x > h.x + 0.45f && x < h.x + h.w - 0.45f &&
            z > h.y + 0.45f && z < h.y + h.h - 0.05f) return i;
    }
    return -1;
}

static int nearbyHouseDoor(const PlayerS& p, float maxDist, float* outDist = nullptr) {
    int best = -1;
    float bestDist = maxDist;
    for (int i = 0; i < (int)W.objs.size(); i++) {
        const Obj& h = W.objs[i];
        if (h.type != O_HOUSE) continue;
        const float dx = h.x + h.w / 2 + 0.5f;
        const float outsideZ = h.y + h.h + 0.72f;
        const float insideZ = h.y + h.h - 0.5f;
        float d = std::min(hypotf(p.x - dx, p.z - outsideZ), hypotf(p.x - dx, p.z - insideZ));
        if (d < bestDist) { bestDist = d; best = i; }
    }
    if (outDist) *outDist = bestDist;
    return best;
}

static void repairDoor(PlayerS& p) {
    if (!p.alive) return;
    // R ripara anche l'auto danneggiata vicina (2 rottami, +35 resistenza).
    {
        Car* best = nullptr; float bestD = 2.7f;
        for (auto& kv : CARS) {
            Car& c = kv.second;
            if (c.hp >= 100.f) continue;
            float d = hypotf(p.x - c.x, p.z - c.z);
            if (d < bestD) { bestD = d; best = &c; }
        }
        float doorD = 1e9f;
        nearbyHouseDoor(p, 2.0f, &doorD);
        if (best && bestD <= doorD + 0.4f) {
            if (!invTake(p, I_SCRAP, 2)) {
                sendText(p.id, 3, "Servono 2 rottami per riparare l'auto.");
                return;
            }
            best->hp = std::min(100.f, best->hp + 35.f);
            p.invDirty = true;
            sendText(p.id, 1, "Auto riparata: " + std::to_string((int)best->hp) + "/100.");
            return;
        }
    }
    float d = 0.f;
    int id = nearbyHouseDoor(p, 2.0f, &d);
    if (id < 0) { sendText(p.id, 3, "Avvicinati a una porta per ripararla."); return; }
    Obj& h = W.objs[id];
    int current = std::max(0, (int)h.hp);
    if (current >= DOOR_MAX_DURABILITY) { sendText(p.id, 0, "La porta e' gia' in buone condizioni."); return; }
    if (!invTake(p, I_WOOD, DOOR_REPAIR_WOOD)) {
        sendText(p.id, 3, "Servono 2 tronchi di legno per riparare la porta.");
        return;
    }
    h.hp = (int16_t)std::min(DOOR_MAX_DURABILITY, current + DOOR_REPAIR_AMOUNT);
    W.touch(id);
    sendText(p.id, 1, "Porta riparata: " + std::to_string(h.hp) + "/100.");
}

// ------------------------------------------------------------ interazione (E)
// Un'unica selezione del bersaglio, usata sia dall'azione sia dal prompt
// "[E] ..." a schermo: quello che leggi e' esattamente quello che succede.
// Prima la porta vinceva sempre sulle casse vicine e i cespugli vuoti
// "bloccavano" la cassa dietro di loro: premere E sembrava non fare nulla.
enum InteractKind { IK_NONE, IK_CRATE, IK_BUSH, IK_ENTER, IK_EXIT, IK_LOOT_HOUSE, IK_HOUSE_DONE, IK_CAR, IK_CAR_LOCKED, IK_EXIT_CAR, IK_CAR_BROKEN };
struct InteractTarget { int kind = IK_NONE; int id = -1; float dist = 1e9f; };
static constexpr float INTERACT_RANGE = 1.9f;  // distanza dal bordo dell'oggetto

static InteractTarget interactTarget(const PlayerS& p) {
    InteractTarget t;
    if (!p.alive) return t;
    if (p.inCar >= 0) { t.kind = IK_EXIT_CAR; t.id = p.inCar; t.dist = 0; return t; }
    int insideId = houseContaining(p.x, p.z);
    if (insideId >= 0) {
        const Obj& h = W.objs[insideId];
        float doorX = h.x + h.w / 2 + 0.5f;
        float innerDoorZ = h.y + h.h - 0.5f;
        float d = hypotf(p.x - doorX, p.z - innerDoorZ);
        t.id = insideId; t.dist = d;
        if (d < 1.55f) t.kind = IK_EXIT;
        else t.kind = (day - h.state < 2) ? IK_HOUSE_DONE : IK_LOOT_HOUSE;
        return t;
    }
    // Oggetto piu' vicino tra casse e cespugli con bacche (quelli vuoti no).
    int bestObj = -1; float bestObjD = 1e9f;
    int px = (int)floorf(p.x), pz = (int)floorf(p.z);
    for (int j = pz - 3; j <= pz + 3; j++)
        for (int i = px - 3; i <= px + 3; i++) {
            int o = W.objAt(i, j);
            if (o < 0) continue;
            const Obj& ob = W.objs[o];
            if (ob.type != O_CRATE && !(ob.type == O_BUSH && ob.state == 1)) continue;
            float cx = clampf(p.x, (float)ob.x, (float)(ob.x + ob.w));
            float cz = clampf(p.z, (float)ob.y, (float)(ob.y + ob.h));
            float d = hypotf(p.x - cx, p.z - cz);
            if (d < bestObjD) { bestObjD = d; bestObj = o; }
        }
    // Porta piu' vicina.
    int bestDoor = -1; float bestDoorD = 1e9f;
    for (int i = 0; i < (int)W.objs.size(); i++) {
        const Obj& h = W.objs[i];
        if (h.type != O_HOUSE) continue;
        float d = hypotf(p.x - (h.x + h.w / 2 + 0.5f), p.z - (h.y + h.h + 0.72f));
        if (d < bestDoorD) { bestDoorD = d; bestDoor = i; }
    }
    bool objOk = bestObj >= 0 && bestObjD <= INTERACT_RANGE;
    bool doorOk = bestDoor >= 0 && bestDoorD < 1.65f;
    // Auto libera piu' vicina
    int bestCar = -1; float bestCarD = 1e9f;
    for (auto& kv : CARS) {
        const Car& c = kv.second;
        if (c.driver >= 0) continue;
        float d = hypotf(p.x - c.x, p.z - c.z);
        if (d < bestCarD) { bestCarD = d; bestCar = c.id; }
    }
    bool carOk = bestCar >= 0 && bestCarD < 2.35f;
    float objAdj = objOk ? bestObjD : 1e9f;
    float doorAdj = doorOk ? bestDoorD + 0.35f : 1e9f;  // la cassa vince sulla porta
    float carAdj = carOk ? bestCarD - 0.4f : 1e9f;       // distanza dal centro, non dal bordo
    if (carOk && carAdj <= objAdj && carAdj <= doorAdj) {
        const Car& c = CARS[bestCar];
        t.kind = c.hp <= 0 ? IK_CAR_BROKEN
               : (c.unlocked || invCount(p, I_CARKEY) > 0) ? IK_CAR : IK_CAR_LOCKED;
        t.id = bestCar; t.dist = bestCarD;
    } else if (objOk && objAdj <= doorAdj) {
        t.kind = W.objs[bestObj].type == O_CRATE ? IK_CRATE : IK_BUSH;
        t.id = bestObj; t.dist = bestObjD;
    } else if (doorOk) {
        t.kind = IK_ENTER; t.id = bestDoor; t.dist = bestDoorD;
    }
    return t;
}

static void interact(PlayerS& p) {
    if (!p.alive) return;
    InteractTarget t = interactTarget(p);
    if (t.kind == IK_NONE || t.id < 0) return;
    if (t.kind == IK_EXIT_CAR) { exitCar(p); return; }
    if (t.kind == IK_CAR || t.kind == IK_CAR_LOCKED || t.kind == IK_CAR_BROKEN) { enterCar(p, t.id); return; }
    if (t.kind == IK_CRATE) { openCrate(p, t.id); return; }
    Obj& ob = W.objs[t.id];
    switch (t.kind) {
        case IK_EXIT: {
            if (ob.hp > 0) ob.hp = (int16_t)-ob.hp;
            p.x = p.tx = p.rx = ob.x + ob.w / 2 + 0.5f;
            p.z = p.tz = p.rz = ob.y + ob.h + 0.72f;
            if (ob.hp < 0) ob.hp = (int16_t)-ob.hp;
            W.touch(t.id);
            syncPlayerPosition(p);
            break;
        }
        case IK_HOUSE_DONE:
            sendText(p.id, 3, "Questa casa e' gia' stata saccheggiata.");
            break;
        case IK_LOOT_HOUSE:
            ob.state = day; W.touch(t.id);
            lootRolls(p, 3, "Casa");
            alertZombies(p.x, p.z, 8);
            break;
        case IK_ENTER: {
            if (ob.hp > 0) ob.hp = (int16_t)-ob.hp;  // apri
            p.x = p.tx = p.rx = ob.x + ob.w / 2 + 0.5f;
            p.z = p.tz = p.rz = ob.y + ob.h - 1.5f;
            if (ob.hp < 0) ob.hp = (int16_t)-ob.hp;  // richiudi dietro al giocatore
            W.touch(t.id);
            syncPlayerPosition(p);
            break;
        }
        case IK_BUSH:
            ob.state = 0; ob.t = 90; W.touch(t.id); bushWait.insert(t.id);
            giveOrDrop(p, I_BERRY, gRng.r(2, 3));
            break;
        default: break;
    }
}

static void useItem(PlayerS& p) {
    if (!p.alive) return;
    Slot& s = p.inv[p.sel];
    if (!s.item) return;
    const ItemDef& d = itemDef(s.item);
    if (d.kind == K_FOOD) {
        if (p.hunger >= 99) { sendText(p.id, 3, "Non hai fame."); return; }
        p.hunger = std::min(100.f, p.hunger + d.val);
        if (s.item == I_CAN) p.hp = std::min(100.f, p.hp + 5);
        consume(s); p.invDirty = true;
    } else if (d.kind == K_HEAL) {
        if (p.hp >= 99) { sendText(p.id, 3, "Sei in piena salute."); return; }
        p.hp = std::min(100.f, p.hp + d.val);
        consume(s); p.invDirty = true;
    } else if (d.kind == K_PLACE) {
        int tx = (int)floorf(p.x + cosf(p.aim) * 1.4f), tz = (int)floorf(p.z + sinf(p.aim) * 1.4f);
        bool bad = !W.inb(tx, tz) || W.solid(tx, tz) || W.objAt(tx, tz) >= 0;
        for (auto& q : P)
            if (q.used && q.alive && (int)floorf(q.x) == tx && (int)floorf(q.z) == tz) bad = true;
        for (auto& kv : Z)
            if ((int)floorf(kv.second.x) == tx && (int)floorf(kv.second.z) == tz) bad = true;
        if (bad) { sendText(p.id, 3, "Non puoi piazzarlo qui."); return; }
        Obj o;
        o.type = s.item == I_FIRE ? O_FIRE : O_WALL;
        o.x = (int16_t)tx; o.y = (int16_t)tz; o.hp = s.item == I_FIRE ? 20 : 90;
        int id = W.addObj(o);
        W.touch(id);
        consume(s); p.invDirty = true;
    }
}

static bool canCraft(const PlayerS& p, const Recipe& r) {
    for (int k = 0; k < 3; k++) if (r.in[k] && invCount(p, r.in[k]) < r.inN[k]) return false;
    return true;
}
static void craftItem(PlayerS& p, int idx) {
    auto& R = recipes();
    if (idx < 0 || idx >= (int)R.size() || !p.alive) return;
    const Recipe& r = R[idx];
    if (!canCraft(p, r)) { sendText(p.id, 3, "Materiali insufficienti."); return; }
    for (int k = 0; k < 3; k++) if (r.in[k]) invTake(p, r.in[k], r.inN[k]);
    giveOrDrop(p, r.out, r.outN);
}
static void dropSlot(PlayerS& p, int slot, int n = 0) {  // n=0: tutto lo stack
    if (slot < 0 || slot >= INV_SLOTS || !p.alive) return;
    Slot& s = p.inv[slot];
    if (!s.item) return;
    int drop = n <= 0 ? s.n : std::min(n, (int)s.n);
    spawnDrop(s.item, drop, p.x + cosf(p.aim) * 0.9f, p.z + sinf(p.aim) * 0.9f, 1.5f);
    s.n = (uint8_t)(s.n - drop);
    if (!s.n) s.item = 0;
    p.invDirty = true;
}
static void invSwap(PlayerS& p, int a, int b) {
    if (a < 0 || a >= INV_SLOTS || b < 0 || b >= INV_SLOTS || a == b) return;
    Slot tmp = p.inv[a]; p.inv[a] = p.inv[b]; p.inv[b] = tmp;
    p.invDirty = true;
}

// ------------------------------------------------------------ teletrasporto e comandi
static void teleportTo(PlayerS& p, float x, float z) {
    emit(Ev{EV_TELE, p.x, p.z, 0, 0});
    float nx = x, nz = z;
    freeSpotNear(nx, nz);
    p.x = p.tx = p.rx = nx; p.z = p.tz = p.rz = nz;
    p.posLock = 0.6f; p.tpCd = 30;
    emit(Ev{EV_TELE, nx, nz, 0, 0});
    if (p.id != 0) { net::W w; w.u8(M_SETPOS).u16((unsigned)(nx * 100)).u16((unsigned)(nz * 100)); sendToPlayer(p.id, w.b); }
}
static PlayerS* findPlayer(const string& name) {
    string n = lower(name);
    for (auto& p : P) if (p.used && p.st == 2 && lower(p.name) == n) return &p;
    for (auto& p : P) if (p.used && p.st == 2 && lower(p.name).rfind(n, 0) == 0) return &p;
    return nullptr;
}
static void sendPlist();

static void execTp(PlayerS& req, PlayerS& tgt, int mode) {  // mode 0: req va da tgt; 1: tgt va da req
    PlayerS& mover = mode == 0 ? req : tgt;
    PlayerS& dest = mode == 0 ? tgt : req;
    if (!mover.alive || !dest.alive) { sendText(req.id, 3, "Teletrasporto non possibile (giocatore morto)."); return; }
    if (mover.tpCd > 0) { sendText(req.id, 3, mover.name + " deve attendere " + std::to_string((int)mover.tpCd + 1) + "s."); return; }
    teleportTo(mover, dest.x, dest.z);
    sendText(-1, 1, mover.name + " si e' teletrasportato da " + dest.name + ".");
}

static void handleChat(int pid, string txt) {
    if (txt.empty() || !P[pid].used) return;
    PlayerS& p = P[pid];
    if (txt[0] != '/') { sendText(-1, 0, p.name + ": " + txt); return; }
    auto tk = splitWs(txt);
    string c = lower(tk[0]);
    if (c == "/help") {
        sendText(pid, 1, "/tp <nome>  /tphere <nome>  /tpa  /tpd  /perm ask|all|none  /list  /spawn");
        if (pid == 0) sendText(pid, 1, "Owner: /setspawn (imposta il punto di spawn dove ti trovi)");
    } else if (c == "/list") {
        string s = "Giocatori: ";
        for (auto& q : P) if (q.used && q.st == 2) s += q.name + (q.alive ? "" : "(morto)") + " ";
        sendText(pid, 1, s);
    } else if (c == "/perm" || c == "/tpmode") {
        string m = tk.size() > 1 ? lower(tk[1]) : "";
        if (m == "none") p.tpMode = 0; else if (m == "ask") p.tpMode = 1; else if (m == "all") p.tpMode = 2;
        else { sendText(pid, 3, "Uso: /perm ask|all|none"); return; }
        sendText(pid, 1, string("Permesso teletrasporto: ") + (p.tpMode == 0 ? "NESSUNO" : p.tpMode == 1 ? "CHIEDI" : "TUTTI"));
    } else if (c == "/tp" || c == "/tphere") {
        if (tk.size() < 2) { sendText(pid, 3, "Uso: " + c + " <nome>"); return; }
        PlayerS* t = findPlayer(tk[1]);
        if (!t || t == &p) { sendText(pid, 3, "Giocatore non trovato."); return; }
        int mode = c == "/tp" ? 0 : 1;
        if (t->tpMode == 0) sendText(pid, 3, t->name + " non accetta teletrasporti.");
        else if (t->tpMode == 2) execTp(p, *t, mode);
        else {
            t->pendFrom = pid; t->pendMode = mode; t->pendT = 25;
            sendText(pid, 1, "Richiesta inviata a " + t->name + ".");
            sendText(t->id, 2, p.name + (mode == 0 ? " vuole teletrasportarsi da te." : " vuole portarti da lui.") + " [Y] accetta  [N] rifiuta");
        }
    } else if (c == "/tpa" || c == "/tpd") {
        if (p.pendFrom < 0 || p.pendT <= 0 || !P[p.pendFrom].used) { sendText(pid, 3, "Nessuna richiesta in sospeso."); return; }
        PlayerS& r = P[p.pendFrom];
        int mode = p.pendMode;
        p.pendFrom = -1; p.pendT = 0;
        if (c == "/tpa") execTp(r, p, mode);
        else { sendText(r.id, 3, p.name + " ha rifiutato il teletrasporto."); sendText(pid, 1, "Rifiutato."); }
    } else if (c == "/spawn") {
        if (p.tpCd > 0) { sendText(pid, 3, "Attendi " + std::to_string((int)p.tpCd + 1) + "s."); return; }
        if (p.alive) teleportTo(p, W.spawnX, W.spawnZ);
    } else if (c == "/setspawn") {
        if (pid != 0) { sendText(pid, 3, "Solo il proprietario della stanza puo' farlo."); return; }
        W.spawnX = p.x; W.spawnZ = p.z; W.fixSpawn();
        sendText(-1, 1, "Il proprietario ha spostato il punto di spawn.");
    } else sendText(pid, 3, "Comando sconosciuto. Scrivi /help");
}

// ------------------------------------------------------------ AI zombie
static void updateZombies(float dt) {
    bool night = dayLight(tod) < 0.4f;
    vector<int> rem;
    for (auto& kv : Z) {
        Zombie& z = kv.second;
        if (z.dead) { rem.push_back(z.id); continue; }
        z.atkCd -= dt; z.hurt -= dt;
        if (fabsf(z.kbx) + fabsf(z.kbz) > 0.1f) {
            moveEnt(z.x, z.z, z.kbx * dt, z.kbz * dt, 0.3f);
            float f = powf(0.02f, dt);
            z.kbx *= f; z.kbz *= f;
        }
        PlayerS* tgt = nullptr;
        float bd = 1e9f;
        bool nearFire = false;
        for (auto& p : P) {
            if (!p.used || p.st != 2 || !p.alive) continue;
            float d = hypotf(p.x - z.x, p.z - z.z);
            if (d < bd) { bd = d; tgt = &p; }
        }
        float tx = 0, tz = 0, spMul = 1;
        bool chase = false;
        if (tgt && bd < (night ? 16.f : 11.f)) {
            chase = true; tx = tgt->x; tz = tgt->z;
            // Se il bersaglio e' dentro una casa, gli zombie puntano al varco
            // d'ingresso: una porta chiusa diventa quindi un ostacolo danneggiabile.
            int hid = houseContaining(tgt->x, tgt->z);
            if (hid >= 0) {
                const Obj& house = W.objs[hid];
                tx = house.x + house.w / 2 + 0.5f;
                tz = house.y + house.h - 0.5f;
            }
        }
        else if (z.noiseT > 0) {
            z.noiseT -= dt;
            if (hypotf(z.nx - z.x, z.nz - z.z) > 1.f) { chase = true; tx = z.nx; tz = z.nz; spMul = 0.8f; }
        } else {
            z.wanderT -= dt;
            if (z.wanderT <= 0) { z.wa = rf(0, PI2); z.wanderT = rf(2, 5); z.wanderGo = gRng.f() < 0.5f; }
            if (z.wanderGo) { chase = true; tx = z.x + cosf(z.wa) * 3; tz = z.z + sinf(z.wa) * 3; spMul = 0.35f; }
        }
        (void)nearFire;
        z.moving = false;
        if (chase) {
            float dx = tx - z.x, dz = tz - z.z, d = hypotf(dx, dz);
            if (d > 0.05f) {
                dx /= d; dz /= d;
                float sp = ZSPD[z.kind] * (night ? 1.15f : 1.f) * spMul;
                float ang = atan2f(dz, dx);
                z.aim = ang;
                if (z.avoidT > 0) { z.avoidT -= dt; ang += z.avoidSign * 1.3f; }
                float ox = z.x, oz = z.z;
                moveEnt(z.x, z.z, cosf(ang) * sp * dt, sinf(ang) * sp * dt, 0.3f);
                float moved = hypotf(z.x - ox, z.z - oz);
                z.moving = moved > 0.001f;
                if (moved < sp * dt * 0.4f) {
                    z.stuckT += dt;
                    if (z.stuckT > 0.35f) { z.avoidT = 0.8f; z.avoidSign = gRng.i(2) ? 1.f : -1.f; z.stuckT = 0; }
                    int o = W.objAt((int)floorf(z.x + dx * 0.6f), (int)floorf(z.z + dz * 0.6f));
                    if (o >= 0) {
                        Obj& ob = W.objs[o];
                        int bx = (int)floorf(z.x + dx * 0.6f);
                        int bz = (int)floorf(z.z + dz * 0.6f);
                        bool wall = ob.type == O_WALL;
                        bool closedDoor = ob.type == O_HOUSE && ob.hp > 0 &&
                            bx == ob.x + ob.w / 2 && bz == ob.y + ob.h - 1;
                        if (wall || closedDoor) {
                            z.wallT += dt;
                            if (z.wallT > 0.8f) {
                                z.wallT = 0;
                                if (wall) {
                                    ob.hp = (int16_t)(ob.hp - (int)(ZDMG[z.kind] * 1.2f));
                                    W.touch(o);
                                    if (ob.hp <= 0) W.kill(o);
                                } else {
                                    // Danno arcade alla durabilita' della porta, senza dettagli realistici.
                                    ob.hp = (int16_t)std::max(0, (int)ob.hp - 4);
                                    W.touch(o);
                                    if (ob.hp == 0) sendText(-1, 3, "Una porta e' stata sfondata dagli zombie!");
                                }
                            }
                        }
                    }
                } else z.stuckT = 0;
            }
            if (z.moving) z.anim += dt;
        }
        if (tgt && bd < 0.95f && z.atkCd <= 0) {
            z.atkCd = ZCD[z.kind];
            hurtPlayer(*tgt, ZDMG[z.kind]);
        }
        bool far = true;
        for (auto& p : P) if (p.used && p.st == 2 && p.alive && hypotf(p.x - z.x, p.z - z.z) < 45) far = false;
        if (far) rem.push_back(z.id);
    }
    for (int id : rem) Z.erase(id);
}

static int aliveCount() {
    int n = 0;
    for (auto& p : P) if (p.used && p.st == 2 && p.alive) n++;
    return n;
}
static int pickKind() {
    float rr = gRng.f();
    float pb = day >= 5 ? std::min(0.18f, 0.03f * (day - 4)) : 0.f;
    float pr = day >= 3 ? std::min(0.35f, 0.07f * (day - 2)) : 0.f;
    if (rr < pb) return 2;
    if (rr < pb + pr) return 1;
    return 0;
}
static bool spawnAroundPlayers(float rmin, float rmax) {
    vector<PlayerS*> al;
    for (auto& p : P) if (p.used && p.st == 2 && p.alive) al.push_back(&p);
    if (al.empty()) return false;
    for (int att = 0; att < 8; att++) {
        PlayerS* p = al[gRng.i((int)al.size())];
        float a = rf(0, PI2), r = rf(rmin, rmax);
        float x = p->x + cosf(a) * r, z = p->z + sinf(a) * r;
        if (blockedAt(x, z, 0.3f)) continue;
        bool close = false;
        for (auto* q : al) if (hypotf(q->x - x, q->z - z) < rmin - 1) close = true;
        if (close) continue;
        spawnZombie(x, z, pickKind());
        return true;
    }
    return false;
}
static void spawnHorde() {
    sendText(-1, 3, "!!! UN'ORDA DI ZOMBIE STA ARRIVANDO !!!");
    int n = 12 + day * 2;
    for (int i = 0; i < n; i++)
        if (!spawnAroundPlayers(18, 26)) break;
    for (auto& kv : Z) {
        PlayerS* t = nullptr;
        for (auto& p : P) if (p.used && p.st == 2 && p.alive) { t = &p; break; }
        if (t && kv.second.noiseT <= 0) { kv.second.noiseT = 20; kv.second.nx = t->x; kv.second.nz = t->z; }
    }
}

static float spawnAcc = 0;
static void trySpawn(float dt) {
    int na = aliveCount();
    if (!na) return;
    bool night = dayLight(tod) < 0.4f;
    float cap = (5.f + 3.f * na) * (night ? 2.4f : 1.f) + 2.f * (day - 1);
    cap = std::min(cap, 110.f);
    spawnAcc += dt;
    float step = night ? 0.25f : 0.6f;
    if (spawnAcc < step) return;
    spawnAcc = 0;
    if ((float)Z.size() < cap) spawnAroundPlayers(14, 24);
}

// ------------------------------------------------------------ rete host
static void sendPlist() {
    net::W w; w.u8(M_PLIST);
    int n = 0;
    for (auto& p : P) if (p.used && p.st == 2) n++;
    w.u8(n);
    for (auto& p : P)
        if (p.used && p.st == 2) w.u8(p.id).str(p.name).u8(p.look.hair).u8(p.look.hairCol).u8(p.look.skin).u8(p.look.shirt).u8(p.look.pants);
    for (int i = 1; i < MAX_PLAYERS; i++) if (P[i].used && P[i].st == 2) sendToPlayer(i, w.b);
}
static void sendInv(int i) {
    net::W w; w.u8(M_INV);
    for (auto& s : P[i].inv) w.u8(s.item).u8(s.n);
    sendToPlayer(i, w.b);
}
static void sendWelcome(int i) {
    net::W w;
    w.u8(M_WELCOME).u8(i).u16((unsigned)(W.spawnX * 100)).u16((unsigned)(W.spawnZ * 100)).u16(day).u16((unsigned)(tod * 60000));
    vector<std::pair<uint8_t, uint8_t>> runs;
    for (size_t k = 0; k < W.tile.size(); k++) {
        if (!runs.empty() && runs.back().second == W.tile[k] && runs.back().first < 255) runs.back().first++;
        else runs.push_back({1, W.tile[k]});
    }
    w.u32((uint32_t)runs.size());
    for (auto& r : runs) w.u8(r.first).u8(r.second);
    uint32_t cnt = 0;
    for (auto& o : W.objs) if (o.type != O_NONE) cnt++;
    w.u32((uint32_t)W.objs.size()).u32(cnt);
    for (size_t id = 0; id < W.objs.size(); id++) {
        const Obj& o = W.objs[id];
        if (o.type == O_NONE) continue;
        w.u16((unsigned)id).u8(o.type).u16(o.x).u16(o.y).u8(o.w).u8(o.h).u16((uint16_t)o.hp).u16((uint16_t)o.state);
    }
    w.u8((unsigned)CARS.size());
    for (auto& kv : CARS) {
        const Car& c = kv.second;
        w.u16(c.id).u16((unsigned)(c.x * 100)).u16((unsigned)(c.z * 100))
            .u8((int)(fmodf(c.angle + PI2 * 4, PI2) / PI2 * 256) & 255)
            .u8(c.color).u8(c.driver + 1).u8(c.unlocked ? 1 : 0)
            .u8((unsigned)clampf(c.hp, 0, 100));
    }
    sendToPlayer(i, w.b);
}
static void initPlayerFresh(PlayerS& p, int idx) {
    p.alive = true; p.hp = 100; p.hunger = 100; p.stam = 100; p.exhaust = false;
    for (auto& s : p.inv) s = Slot();
    invGive(p, I_BANDAGE, 1); invGive(p, I_CAN, 1); invGive(p, I_BERRY, 3);
    p.sel = 0;
    float x = W.spawnX + (idx - 2) * 0.9f, z = W.spawnZ;
    if (blockedAt(x, z, 0.3f)) { x = W.spawnX; z = W.spawnZ; freeSpotNear(x, z); }
    p.x = p.tx = p.rx = x; p.z = p.tz = p.rz = z;
    p.inCar = -1; p.openCrate = -1;
    p.posLock = 0.6f; p.invDirty = true;
}
static void startGame() {
    gameStarted = true; gameOver = false; day = 1; tod = 0.04f; hordeDone = false;
    Z.clear(); D.clear(); parts.clear(); bushWait.clear();
    crateLoot.clear(); cratesSinceKey = 0;
    initCarsFromWorld();
    for (int i = 0; i < MAX_PLAYERS; i++) if (P[i].used && P[i].st == 2) initPlayerFresh(P[i], i);
    for (int i = 1; i < MAX_PLAYERS; i++) if (P[i].used && P[i].st == 2) { sendWelcome(i); sendInv(i); }
    sendPlist();
    scene = S_GAME;
    cameraMouseLock = true;
    sendText(-1, 1, "Sopravvivi! /help per i comandi.");
}
static void dropPlayer(int i) {
    PlayerS& p = P[i];
    if (p.inCar >= 0) {
        auto it = CARS.find(p.inCar);
        if (it != CARS.end() && it->second.driver == i) it->second.driver = -1;
        p.inCar = -1;
    }
    if (p.used) {
        for (auto& s : p.inv) if (s.item) spawnDrop(s.item, s.n, p.x, p.z);
        sendText(-1, 1, p.name + " ha lasciato la partita.");
    }
    p.peer.close();
    if (p.sheet.id) UnloadTexture(p.sheet);
    p = PlayerS();
    sendPlist();
    checkGameOver();
}

static void hostHandle(int i, const vector<uint8_t>& m) {
    net::R r(m);
    int t = r.u8();
    PlayerS& p = P[i];
    if (t == M_HELLO) {
        if (p.st != 1) return;
        string nm = sanitizeName(r.str());
        Look L;
        L.hair = r.u8() % N_HAIR; L.hairCol = r.u8() % N_HAIRCOL; L.skin = r.u8() % N_SKIN; L.shirt = r.u8() % N_SHIRT; L.pants = r.u8() % N_PANTS;
        if (!r.ok) { p.peer.dead = true; return; }
        string base = nm.empty() ? "Player" : nm;
        nm = base;
        for (int k = 2;; k++) {
            bool taken = false;
            for (int q = 0; q < MAX_PLAYERS; q++) if (q != i && P[q].used && P[q].name == nm) taken = true;
            if (!taken) break;
            nm = base + std::to_string(k);
        }
        p.name = nm; p.look = L; p.used = true; p.st = 2; p.id = i; p.tpMode = 1;
        if (gameStarted) {
            initPlayerFresh(p, i);
            sendWelcome(i); sendInv(i);
            sendText(-1, 1, nm + " si e' unito alla partita.");
        }
        sendPlist();
        return;
    }
    if (p.st != 2) return;
    if (t == M_INPUT) {
        uint8_t fl = r.u8();
        float aim = r.u8() * (PI2 / 256.f), x = r.u16() / 100.f, z = r.u16() / 100.f;
        int sel = r.u8();
        if (!r.ok) return;
        p.sel = sel % INV_SLOTS; p.atk = (fl & 1) && p.inCar < 0; p.moving = fl & 4; p.aiming = fl & 64;
        p.driveBoost = fl & 2;
        if (p.inCar < 0) p.aim = aim;
        if (p.posLock <= 0 && p.alive && p.inCar < 0) {
            if (hypotf(x - p.x, z - p.z) < 8.f) { p.x = x; p.z = z; }
            else { net::W w; w.u8(M_SETPOS).u16((unsigned)(p.x * 100)).u16((unsigned)(p.z * 100)); sendToPlayer(p.id, w.b); p.posLock = 0.5f; }
        }
        if (fl & 8) interact(p);
        if (fl & 16) useItem(p);
        if (fl & 32) repairDoor(p);
    } else if (t == M_CRAFT) craftItem(p, r.u8());
    else if (t == M_DROP) { int slot = r.u8(), n = r.u8(); if (r.ok) dropSlot(p, slot, n); }
    else if (t == M_DRIVE) {
        int th = (int8_t)r.u8(), st = (int8_t)r.u8(), br = r.u8();
        if (r.ok) { p.driveThrottle = th / 100.f; p.driveSteer = st / 100.f; p.driveBrake = br != 0; }
    }
    else if (t == M_INVACT) {
        int act = r.u8(), a = r.u8(), b = r.u8();
        if (r.ok) {
            if (act == 0) invSwap(p, a, b);
            else if (act == 1) dropSlot(p, a, b);  // b=0 tutto, altrimenti quantita'
        }
    }
    else if (t == M_CRATE) {
        int act = r.u8(), idx = (int8_t)r.u8();
        if (r.ok) {
            if (act == 0) closeCrate(p);
            else if (act == 1) takeFromCrate(p, idx);
            else if (act == 2) takeFromCrate(p, -1);
        }
    }
    else if (t == M_CHAT) { string s = r.str(); if (r.ok) handleChat(i, s); }
}

static void hostNetPump() {
    if (relayMode) {
        if (relayStage == 1) {
            if (relayPeer.ws) {
                if (relayPeer.wsState() == 2) {
                    relayPeer.send(vector<uint8_t>{1});  // crea stanza sul relay
                    relayStage = 2;
                } else if (relayPeer.wsState() == 3 || GetTime() - connectT > 90.0) {
                    toMenu("Server stanze non raggiungibile. Controlla Impostazioni > Server stanze.");
                }
                return;
            }
            int r = net::connectPoll(connFd);
            if (r == 1) {
                relayPeer = net::Peer();
                relayPeer.fd = connFd;
                relayPeer.send(vector<uint8_t>{1});  // crea stanza sul relay
                relayStage = 2;
            } else if (r < 0 || GetTime() - connectT > 8.0) {
                net::closeSock(connFd); connFd = -1;
                toMenu("Server stanze non raggiungibile. Controlla Impostazioni > Server stanze.");
            }
            return;
        }
        relayPeer.pump();
        vector<uint8_t> m;
        while (relayPeer.pop(m)) {
            if (m.size() >= 7 && m[0] == 2) {
                relayCode.assign((const char*)m.data() + 1, 6);
                roomCode = relayCode;
                relayStage = 3;
                netStatus = "";
            } else if (m.size() >= 2 && m[0] == 5) {
                int slot = m[1];
                if (slot >= 1 && slot < MAX_PLAYERS && P[slot].st == 0) {
                    P[slot] = PlayerS();
                    P[slot].st = 1; P[slot].id = slot; P[slot].peer.fd = -2;  // virtuale via relay
                }
            } else if (m.size() >= 2 && m[0] == 6) {
                int slot = m[1];
                if (slot >= 1 && slot < MAX_PLAYERS && P[slot].st != 0) dropPlayer(slot);
            } else if (m.size() >= 3 && m[0] == 7) {
                int slot = m[1];
                if (slot >= 1 && slot < MAX_PLAYERS && P[slot].st != 0)
                    hostHandle(slot, vector<uint8_t>(m.begin() + 2, m.end()));
            }
        }
        if (relayPeer.dead && relayStage >= 2)
            toMenu("Connessione al server stanze persa.");
        return;
    }
    if (listenFd >= 0)
        for (;;) {
            intptr_t fd = net::acceptOne(listenFd);
            if (fd < 0) break;
            int slot = -1;
            for (int i = 1; i < MAX_PLAYERS; i++) if (P[i].st == 0) { slot = i; break; }
            if (slot < 0) {
                net::Peer t; t.fd = fd;
                net::W w; w.u8(M_REJECT).str("Stanza piena (max 5 giocatori)");
                t.send(w.b); t.pump(); t.close();
                continue;
            }
            P[slot] = PlayerS();
            P[slot].st = 1; P[slot].id = slot; P[slot].peer.fd = fd;
        }
    for (int i = 1; i < MAX_PLAYERS; i++) {
        if (P[i].st == 0) continue;
        P[i].peer.pump();
        vector<uint8_t> m;
        while (P[i].st != 0 && P[i].peer.pop(m)) hostHandle(i, m);
        if (P[i].peer.dead) dropPlayer(i);
    }
}

static void sendSnapshots() {
    std::sort(W.dirty.begin(), W.dirty.end());
    W.dirty.erase(std::unique(W.dirty.begin(), W.dirty.end()), W.dirty.end());
    net::W ow;
    ow.u16((unsigned)W.dirty.size());
    for (int id : W.dirty) {
        const Obj& o = W.objs[id];
        ow.u16((unsigned)id).u8(o.type).u16(o.x).u16(o.y).u8(o.w).u8(o.h).u16((uint16_t)o.hp).u16((uint16_t)o.state);
    }
    net::W ew;
    unsigned ne = (unsigned)std::min<size_t>(evOut.size(), 60);
    ew.u8(ne);
    for (unsigned k = 0; k < ne; k++) {
        const Ev& e = evOut[k];
        ew.u8(e.t).u16((unsigned)(e.a * 100)).u16((unsigned)(e.b * 100)).u16((unsigned)(e.c * 100)).u16((unsigned)(e.d * 100));
    }
    for (int i = 1; i < MAX_PLAYERS; i++) {
        if (P[i].st != 2 || !canSendPlayer(i)) continue;
        float cx = P[i].x, cz = P[i].z;
        if (!P[i].alive) for (auto& q : P) if (q.used && q.alive) { cx = q.x; cz = q.z; break; }
        net::W w;
        w.u8(M_SNAP).u16(day).u16((unsigned)(tod * 60000));
        int n = 0;
        for (auto& q : P) if (q.used && q.st == 2) n++;
        w.u8(n);
        for (auto& q : P) {
            if (!q.used || q.st != 2) continue;
            unsigned fl = (q.alive ? 1 : 0) | (q.atk ? 2 : 0) | (q.moving ? 4 : 0) | (q.inCar >= 0 ? 8 : 0);
            w.u8(q.id).u16((unsigned)(q.x * 100)).u16((unsigned)(q.z * 100))
                .u8((int)(fmodf(q.aim + PI2 * 4, PI2) / PI2 * 256) & 255).u8(fl)
                .u8((unsigned)clampf(q.hp, 0, 100)).u8((unsigned)clampf(q.hunger, 0, 100)).u8(q.inv[q.sel].item);
        }
        vector<const Zombie*> zs;
        for (auto& kv : Z) if (!kv.second.dead && hypotf(kv.second.x - cx, kv.second.z - cz) < 36) zs.push_back(&kv.second);
        w.u16((unsigned)zs.size());
        for (auto* z : zs)
            w.u16(z->id).u8(z->kind).u16((unsigned)(z->x * 100)).u16((unsigned)(z->z * 100))
                .u8((unsigned)clampf(z->hp / z->maxhp * 100.f, 1, 100)).u8((int)(fmodf(z->aim + PI2 * 4, PI2) / PI2 * 256) & 255).u8(z->moving ? 1 : 0);
        vector<const Drop*> ds;
        for (auto& kv : D) if (hypotf(kv.second.x - cx, kv.second.z - cz) < 32) ds.push_back(&kv.second);
        w.u16((unsigned)ds.size());
        for (auto* d : ds) w.u16(d->id).u8(d->item).u8(d->n).u16((unsigned)(d->x * 100)).u16((unsigned)(d->z * 100));
        w.u8((unsigned)CARS.size());
        for (auto& kv : CARS) {
            const Car& c = kv.second;
            w.u16(c.id).u16((unsigned)(c.x * 100)).u16((unsigned)(c.z * 100))
                .u8((int)(fmodf(c.angle + PI2 * 4, PI2) / PI2 * 256) & 255)
                .u8(c.color).u8(c.driver + 1).u8(c.unlocked ? 1 : 0)
                .u8((unsigned)clampf(c.hp, 0, 100));
        }
        w.raw(ow.b).raw(ew.b);
        sendToPlayer(i, w.b);
    }
    W.dirty.clear();
    evOut.clear();
}

// ------------------------------------------------------------ ciclo host
static void onNewDay() {
    sendText(-1, 1, "=== Giorno " + std::to_string(day) + " === Un'altra alba, sei ancora vivo!");
    hordeDone = false;
    for (auto& p : P)
        if (p.used && p.st == 2 && !p.alive) {
            p.alive = true; p.hp = 100; p.hunger = 60; p.stam = 100;
            for (auto& s : p.inv) s = Slot();
            invGive(p, I_BERRY, 2);
            teleportTo(p, W.spawnX, W.spawnZ);
            p.tpCd = 0;
            sendText(-1, 1, p.name + " e' tornato in vita.");
        }
}

static float snapAcc = 0;
static void hostUpdate(float dt) {
    float L0 = dayLight(tod);
    tod += dt / DAY_LEN;
    if (tod >= 1) { tod -= 1; day++; onNewDay(); }
    float L = dayLight(tod);
    if (L0 >= 0.5f && L < 0.5f && tod > 0.3f) {
        sendText(-1, 1, "Sta calando la notte... gli zombie si fanno piu' numerosi.");
        if (day % 5 == 0 && !hordeDone) { hordeDone = true; spawnHorde(); }
    }
    for (int i = 0; i < MAX_PLAYERS; i++) {
        PlayerS& p = P[i];
        if (!p.used || p.st != 2) continue;
        p.atkCd -= dt; p.posLock -= dt; p.tpCd -= dt; p.hurt -= dt;
        if (p.pendT > 0) { p.pendT -= dt; if (p.pendT <= 0) p.pendFrom = -1; }
        if (i != 0) { p.tx = p.x; p.tz = p.z; }
        if (!p.alive) continue;
        p.hungerT += dt;
        if (p.hungerT >= HUNGER_TICK) { p.hungerT -= HUNGER_TICK; p.hunger = std::max(0.f, p.hunger - 1); }
        if (p.hunger <= 0) hurtPlayer(p, STARVE_DPS * dt, false);
        else if (p.hunger > 50 && p.hp < 100) p.hp = std::min(100.f, p.hp + REGEN_DPS * dt);
        if (p.alive)
            for (int fid : W.fires) {
                const Obj& f = W.objs[fid];
                if (hypotf(p.x - (f.x + 0.5f), p.z - (f.y + 0.5f)) < 3.5f && p.hp < 100) p.hp = std::min(100.f, p.hp + FIRE_HEAL_DPS * dt);
            }
        if (p.alive && p.atk && p.atkCd <= 0 && p.inCar < 0) doAttack(p);
        if (!p.alive) continue;
        for (auto it = D.begin(); it != D.end();) {
            Drop& d = it->second;
            bool rm = false;
            if (d.delay <= 0 && hypotf(d.x - p.x, d.z - p.z) < 0.8f) {
                int left = invGive(p, d.item, d.n);
                d.n = (uint8_t)left;
                if (!left) rm = true;
            }
            if (rm) it = D.erase(it); else ++it;
        }
    }
    for (auto it = D.begin(); it != D.end();) {
        it->second.life -= dt; it->second.delay -= dt;
        if (it->second.life <= 0) it = D.erase(it); else ++it;
    }
    updateCars(dt);
    updateZombies(dt);
    trySpawn(dt);
    for (auto it = bushWait.begin(); it != bushWait.end();) {
        Obj& b = W.objs[*it];
        b.t -= dt;
        if (b.type != O_BUSH) it = bushWait.erase(it);
        else if (b.t <= 0) { b.state = 1; W.touch(*it); it = bushWait.erase(it); }
        else ++it;
    }
    for (int i = 0; i < MAX_PLAYERS; i++)
        if (P[i].used && P[i].st == 2 && P[i].invDirty) {
            if (i != 0) sendInv(i);
            P[i].invDirty = false;
        }
    snapAcc += dt;
    if (snapAcc >= 0.05f) { snapAcc = 0; sendSnapshots(); }
}
