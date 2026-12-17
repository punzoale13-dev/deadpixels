#pragma once
// Strato di rete minimale: TCP non bloccante con messaggi a lunghezza prefissata.
// (Volutamente separato da raylib: winsock2.h e raylib.h non vanno d'accordo.)
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <atomic>
#include <memory>
#include <mutex>

namespace net {

bool init();
void shutdown();
std::string localIP();  // IPv4 LAN "migliore" (best effort)

bool listenOn(uint16_t port, intptr_t& fd);
intptr_t acceptOne(intptr_t listenFd);                       // -1 se nessuno
intptr_t connectBegin(const std::string& ip, uint16_t port);  // -1 se errore
int connectPoll(intptr_t fd);                                // 0 attesa, 1 ok, -1 errore
void closeSock(intptr_t fd);

// Stato condiviso di una connessione WebSocket (relay online, es. Render).
// Il thread di rete riempie rx; il gioco svuota con pop().
struct WsShared {
    std::atomic<int> state{0};  // 1 connessione, 2 aperta, 3 fallita/chiusa
    std::mutex m;
    std::vector<std::vector<uint8_t>> rxq, txq;
    intptr_t fd = -1;           // socket (ws semplice)
    void* hWs = nullptr;        // HINTERNET websocket (Windows, wss)
    void* hReq = nullptr;
    void* hConn = nullptr;
    void* hSess = nullptr;
};

struct Peer {
    intptr_t fd = -1;
    bool dead = false;
    std::vector<uint8_t> rx, tx;
    std::shared_ptr<WsShared> ws;   // != nullptr: trasporto WebSocket
    void send(const std::vector<uint8_t>& payload);
    void pump();                        // invia/riceve senza bloccare
    bool pop(std::vector<uint8_t>& m);  // estrae un messaggio completo
    void close();
    // Avvia la connessione WebSocket al relay (ws:// o wss://) in background.
    bool wsConnect(const std::string& url);
    int wsState() const { return ws ? ws->state.load() : 0; }
};

// UPnP: chiede al router di aprire la porta TCP e restituisce l'IP
// pubblico, cosi' il PC host e' raggiungibile da internet senza
// configurare il router a mano. false se UPnP e' spento/non risponde
// o se siamo dietro CGNAT (IP esterno privato).
bool upnpMapPort(uint16_t port, std::string& externalIP);
void upnpUnmapPort(uint16_t port);
std::string upnpLastError();  // motivo dell'ultimo fallimento, per la lobby

// Codice stanza <-> ip:porta (10 caratteri base32, es. "A1B2C-D3E4F")
std::string encodeRoom(const std::string& ip, uint16_t port);
bool decodeRoom(const std::string& code, std::string& ip, uint16_t& port);
bool parseHostPort(const std::string& s, std::string& ip, uint16_t& port);  // "1.2.3.4[:porta]"

struct W {
    std::vector<uint8_t> b;
    W& u8(unsigned v) { b.push_back((uint8_t)v); return *this; }
    W& u16(unsigned v) { b.push_back(v & 255); b.push_back((v >> 8) & 255); return *this; }
    W& u32(uint32_t v) { for (int i = 0; i < 4; i++) b.push_back((v >> (8 * i)) & 255); return *this; }
    W& str(const std::string& s) {
        size_t n = s.size() > 200 ? 200 : s.size();
        u8((unsigned)n);
        b.insert(b.end(), s.begin(), s.begin() + n);
        return *this;
    }
    W& raw(const std::vector<uint8_t>& v) { b.insert(b.end(), v.begin(), v.end()); return *this; }
};

struct R {
    const uint8_t* p;
    size_t n, i = 0;
    bool ok = true;
    explicit R(const std::vector<uint8_t>& v) : p(v.data()), n(v.size()) {}
    uint8_t u8() { if (i + 1 > n) { ok = false; return 0; } return p[i++]; }
    uint16_t u16() { if (i + 2 > n) { ok = false; return 0; } uint16_t v = p[i] | (p[i + 1] << 8); i += 2; return v; }
    uint32_t u32() {
        if (i + 4 > n) { ok = false; return 0; }
        uint32_t v = 0;
        for (int k = 0; k < 4; k++) v |= (uint32_t)p[i + k] << (8 * k);
        i += 4;
        return v;
    }
    std::string str() {
        int l = u8();
        if (i + l > n) { ok = false; return ""; }
        std::string s((const char*)p + i, l);
        i += l;
        return s;
    }
};

}  // namespace net
