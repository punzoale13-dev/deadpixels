#pragma once
// Definizioni condivise: costanti, oggetti, ricette, protocollo di rete.
#include <cstdint>
#include <vector>

// ---------------------------------------------------------------- bilanciamento
// Tutti i numeri "di gameplay" sono qui, cosi' puoi tararli facilmente.
constexpr float DAY_LEN       = 270.f;  // secondi per ciclo giorno/notte
constexpr float HUNGER_TICK   = 7.5f;   // secondi per perdere 1 punto fame
constexpr float STARVE_DPS    = 1.2f;   // danni al secondo a fame 0
constexpr float REGEN_DPS     = 0.5f;   // rigenerazione se fame > 50
constexpr float FIRE_HEAL_DPS = 2.0f;   // rigenerazione vicino a un falo'
constexpr float WALK_SPEED    = 3.1f;
constexpr float SPRINT_SPEED  = 4.7f;
constexpr int DOOR_MAX_DURABILITY = 100;
constexpr int DOOR_REPAIR_WOOD = 2;
constexpr int DOOR_REPAIR_AMOUNT = 35;

constexpr int MAPW = 192, MAPH = 192;
constexpr int MAX_PLAYERS = 5;
constexpr int INV_SLOTS = 16;
constexpr uint16_t DEFAULT_PORT = 27015;
constexpr uint16_t RELAY_PORT = 27016;  // server relay stanze online

enum Tile : uint8_t { T_GRASS, T_DIRT, T_SAND, T_WATER, T_COBBLE };
enum OType : uint8_t { O_NONE, O_TREE, O_ROCK, O_BUSH, O_HOUSE, O_CRATE, O_WALL, O_FIRE };

enum ItemId : uint8_t {
    I_NONE, I_WOOD, I_STONE, I_CLOTH, I_SCRAP, I_BERRY, I_CAN, I_BANDAGE, I_AMMO,
    I_BAT, I_AXE, I_SPEAR, I_PISTOL, I_SHOTGUN, I_FIRE, I_WALL, I_RIFLE, I_CARKEY, I_COUNT
};
enum ItemKind { K_RES, K_FOOD, K_HEAL, K_MELEE, K_GUN, K_PLACE, K_AMMO };

struct ItemDef {
    const char* name;
    ItemKind kind;
    float val;    // fame / cura
    float dmg;    // danno (per pallino se fucile)
    float reach;  // portata
    float cd;     // tempo tra i colpi
    int stack;
};

inline const ItemDef& itemDef(int id) {
    static const ItemDef T[I_COUNT] = {
        {"-", K_RES, 0, 0, 0, 0, 0},
        {"Legno", K_RES, 0, 0, 0, 0, 50},
        {"Pietra", K_RES, 0, 0, 0, 0, 50},
        {"Stoffa", K_RES, 0, 0, 0, 0, 30},
        {"Rottami", K_RES, 0, 0, 0, 0, 50},
        {"Bacche", K_FOOD, 8, 0, 0, 0, 20},
        {"Scatoletta", K_FOOD, 35, 0, 0, 0, 10},
        {"Benda", K_HEAL, 35, 0, 0, 0, 10},
        {"Munizioni", K_AMMO, 0, 0, 0, 0, 60},
        {"Mazza", K_MELEE, 0, 18, 1.3f, 0.55f, 1},
        {"Ascia", K_MELEE, 0, 24, 1.3f, 0.75f, 1},
        {"Lancia", K_MELEE, 0, 30, 2.0f, 0.85f, 1},
        {"Pistola", K_GUN, 0, 32, 13.f, 0.38f, 1},
        {"Fucile a pompa", K_GUN, 0, 13, 8.f, 1.0f, 1},
        {"Falo'", K_PLACE, 0, 0, 0, 0, 5},
        {"Barricata", K_PLACE, 0, 0, 0, 0, 20},
        // Arma arcade: statistiche astratte esclusivamente per il gameplay.
        {"Fucile", K_GUN, 0, 24, 16.f, 0.72f, 1},
        {"Chiavi auto", K_RES, 0, 0, 0, 0, 5},  // si trovano nelle casse, sbloccano un'auto
    };
    return T[id < I_COUNT ? id : 0];
}

struct Recipe {
    ItemId out;
    int outN;
    ItemId in[3];
    int inN[3];
};
inline const std::vector<Recipe>& recipes() {
    static const std::vector<Recipe> R = {
        // Ricette non offensive: cure, riparo e luce per la sopravvivenza.
        {I_BANDAGE, 1, {I_CLOTH, I_NONE, I_NONE}, {2, 0, 0}},
        {I_WALL, 2, {I_WOOD, I_NONE, I_NONE}, {4, 0, 0}},
        {I_FIRE, 1, {I_WOOD, I_STONE, I_NONE}, {5, 3, 0}},
    };
    return R;
}

// Personalizzazione del personaggio
struct Look {
    uint8_t hair = 0, hairCol = 0, skin = 0, shirt = 0, pants = 0;
};
constexpr int N_HAIR = 4, N_HAIRCOL = 8, N_SKIN = 5, N_SHIRT = 8, N_PANTS = 6;

// Protocollo di rete
enum Msg : uint8_t {
    // client -> host
    M_HELLO = 1, M_INPUT, M_CRAFT, M_DROP, M_CHAT, M_DRIVE, M_INVACT, M_CRATE,
    // host -> client
    M_WELCOME = 20, M_PLIST, M_SNAP, M_INV, M_TEXT, M_GAMEOVER, M_REJECT, M_SETPOS, M_CRATELOOT
};
enum EvType : uint8_t { EV_BLOOD = 1, EV_SHOT, EV_SWING, EV_TELE, EV_HURTP, EV_CHOP };
