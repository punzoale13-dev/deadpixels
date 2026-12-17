// DEAD PIXELS - server relay per le stanze online.
// Host e client si collegano in uscita a questo server (niente port
// forwarding, niente IP pubblico): l'host crea una stanza e riceve un
// codice breve, i client entrano con quel codice, il relay inoltra i
// messaggi di gioco tra host e client.
//
// Uso:  deadpixels-relay [porta]        (default 27016)
// Va eseguito su una macchina con IP pubblico (es. un piccolo VPS):
//   g++ -O2 -std=c++17 src/relay.cpp -o deadpixels-relay
//   ./deadpixels-relay 27016
// Nel gioco, Impostazioni > Server stanze: indirizzo:porta di questa macchina.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#ifndef _WIN32
#include <unistd.h>
#endif
#include <map>
#include <string>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET sock_t;
#define BAD_SOCK(s) ((s) == INVALID_SOCKET)
static int lastErr() { return WSAGetLastError(); }
static bool wouldBlock(int e) { return e == WSAEWOULDBLOCK || e == WSAEINPROGRESS; }
static void setNB(sock_t s) { u_long m = 1; ioctlsocket(s, FIONBIO, &m); }
static void closeRaw(sock_t s) { closesocket(s); }
#define SEND_FLAGS 0
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <signal.h>
#include <sys/select.h>
#include <sys/socket.h>
typedef int sock_t;
#define BAD_SOCK(s) ((s) < 0)
static int lastErr() { return errno; }
static bool wouldBlock(int e) { return e == EWOULDBLOCK || e == EAGAIN; }
static void setNB(sock_t s) { int f = fcntl(s, F_GETFL, 0); fcntl(s, F_SETFL, f | O_NONBLOCK); }
static void closeRaw(sock_t s) { ::close(s); }
#ifdef MSG_NOSIGNAL
#define SEND_FLAGS MSG_NOSIGNAL
#else
#define SEND_FLAGS 0
#endif
#endif

// Protocollo relay (messaggi con lunghezza prefissata 4 byte, come il gioco):
//   host   -> relay : [1] crea stanza
//   relay  -> host  : [2][codice 6 caratteri]
//   client -> relay : [3][codice]
//   relay  -> client: [4][ok][slot]        (ok=0: stanza inesistente/piena)
//   relay  -> host  : [5][slot] client entrato   [6][slot] client uscito
//   host   -> relay : [7][slot][messaggio di gioco]
//   relay  -> client: [7][messaggio di gioco]
//   client -> relay : [7][messaggio di gioco]
//   relay  -> host  : [7][slot][messaggio di gioco]
struct Conn {
    sock_t fd = (sock_t)-1;
    std::vector<uint8_t> rx, tx;
    int role = 0;          // 0 attesa, 1 host, 2 client
    std::string room;      // codice stanza
    int slot = -1;         // client: 1..4
    bool dead = false;
};
struct Room {
    Conn* host = nullptr;
    Conn* clients[5] = {nullptr, nullptr, nullptr, nullptr, nullptr};
};
static std::map<std::string, Room> rooms;
static std::vector<Conn*> conns;

static void sendMsg(Conn* c, const std::vector<uint8_t>& payload) {
    if (!c || c->dead) return;
    uint32_t n = (uint32_t)payload.size();
    for (int i = 0; i < 4; i++) c->tx.push_back((n >> (8 * i)) & 255);
    c->tx.insert(c->tx.end(), payload.begin(), payload.end());
    if (c->tx.size() > (8u << 20)) c->dead = true;
}
static std::string makeCode() {
    static const char* ABC = "ABCDEFGHJKMNPQRSTUVWXYZ23456789";  // niente caratteri ambigui
    for (;;) {
        std::string code;
        for (int i = 0; i < 6; i++) code.push_back(ABC[rand() % 31]);
        if (!rooms.count(code)) return code;
    }
}
static void handleMsg(Conn* c, const std::vector<uint8_t>& m) {
    if (m.empty()) return;
    if (c->role == 0 && m[0] == 1) {                     // crea stanza
        c->role = 1;
        c->room = makeCode();
        rooms[c->room].host = c;
        std::vector<uint8_t> r = {2};
        r.insert(r.end(), c->room.begin(), c->room.end());
        sendMsg(c, r);
        printf("Stanza %s creata\n", c->room.c_str());
    } else if (c->role == 0 && m[0] == 3 && m.size() >= 7) {  // entra in stanza
        std::string code((const char*)m.data() + 1, 6);
        auto it = rooms.find(code);
        int slot = -1;
        if (it != rooms.end() && it->second.host && !it->second.host->dead)
            for (int i = 1; i < 5; i++)
                if (!it->second.clients[i]) { slot = i; break; }
        if (slot < 0) {
            sendMsg(c, {4, 0, 0});
            c->dead = true;
            return;
        }
        c->role = 2; c->room = code; c->slot = slot;
        it->second.clients[slot] = c;
        sendMsg(c, {4, 1, (uint8_t)slot});
        sendMsg(it->second.host, {5, (uint8_t)slot});
        printf("Client entrato in %s (slot %d)\n", code.c_str(), slot);
    } else if (m[0] == 7 && c->role == 1 && m.size() >= 2) {  // host -> client
        auto it = rooms.find(c->room);
        if (it == rooms.end()) return;
        int slot = m[1];
        if (slot >= 1 && slot < 5 && it->second.clients[slot]) {
            std::vector<uint8_t> r = {7};
            r.insert(r.end(), m.begin() + 2, m.end());
            sendMsg(it->second.clients[slot], r);
        }
    } else if (m[0] == 7 && c->role == 2) {              // client -> host
        auto it = rooms.find(c->room);
        if (it == rooms.end() || !it->second.host) return;
        std::vector<uint8_t> r = {7, (uint8_t)c->slot};
        r.insert(r.end(), m.begin() + 1, m.end());
        sendMsg(it->second.host, r);
    }
}
static void dropConn(Conn* c) {
    if (c->role == 1) {
        auto it = rooms.find(c->room);
        if (it != rooms.end()) {
            for (int i = 1; i < 5; i++)
                if (it->second.clients[i]) it->second.clients[i]->dead = true;
            rooms.erase(it);
            printf("Stanza %s chiusa (host uscito)\n", c->room.c_str());
        }
    } else if (c->role == 2) {
        auto it = rooms.find(c->room);
        if (it != rooms.end()) {
            if (it->second.clients[c->slot] == c) it->second.clients[c->slot] = nullptr;
            if (it->second.host) sendMsg(it->second.host, {6, (uint8_t)c->slot});
        }
    }
    closeRaw(c->fd);
    delete c;
}

int main(int argc, char** argv) {
    int port = argc > 1 ? atoi(argv[1]) : 27016;
#ifdef _WIN32
    WSADATA d; WSAStartup(MAKEWORD(2, 2), &d);
#else
    signal(SIGPIPE, SIG_IGN);
#endif
    #ifdef _WIN32
    srand((unsigned)time(nullptr) ^ (unsigned)GetCurrentProcessId());
#else
    srand((unsigned)time(nullptr) ^ (unsigned)getpid());
#endif
    sock_t ls = socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, (const char*)&one, sizeof one);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons((uint16_t)port);
    if (bind(ls, (sockaddr*)&a, sizeof a) != 0 || listen(ls, 64) != 0) {
        printf("Impossibile ascoltare sulla porta %d\n", port);
        return 1;
    }
    setNB(ls);
    printf("DEAD PIXELS relay in ascolto sulla porta %d\n", port);
    fflush(stdout);
    setvbuf(stdout, nullptr, _IOLBF, 0);
    for (;;) {
        fd_set rf, wf;
        FD_ZERO(&rf); FD_ZERO(&wf);
        FD_SET(ls, &rf);
        int mx = (int)ls;
        for (Conn* c : conns) {
            FD_SET(c->fd, &rf);
            if (!c->tx.empty()) FD_SET(c->fd, &wf);
            if ((int)c->fd > mx) mx = (int)c->fd;
        }
        timeval tv{0, 50000};
        if (select(mx + 1, &rf, &wf, nullptr, &tv) < 0) continue;
        if (FD_ISSET(ls, &rf)) {
            sock_t s = accept(ls, nullptr, nullptr);
            if (!BAD_SOCK(s)) {
                setNB(s);
                int nd = 1;
                setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char*)&nd, sizeof nd);
                Conn* c = new Conn();
                c->fd = s;
                conns.push_back(c);
            }
        }
        for (Conn* c : conns) {
            if (FD_ISSET(c->fd, &wf)) {
                int n = (int)::send(c->fd, (const char*)c->tx.data(), (int)c->tx.size(), SEND_FLAGS);
                if (n > 0) c->tx.erase(c->tx.begin(), c->tx.begin() + n);
                else if (n < 0 && !wouldBlock(lastErr())) c->dead = true;
            }
            if (FD_ISSET(c->fd, &rf)) {
                uint8_t buf[16384];
                int n = (int)::recv(c->fd, (char*)buf, sizeof buf, 0);
                if (n > 0) c->rx.insert(c->rx.end(), buf, buf + n);
                else if (n == 0 || !wouldBlock(lastErr())) c->dead = true;
            }
            for (;;) {
                if (c->rx.size() < 4) break;
                uint32_t len = c->rx[0] | (c->rx[1] << 8) | (c->rx[2] << 16) | ((uint32_t)c->rx[3] << 24);
                if (len > (1u << 20)) { c->dead = true; break; }
                if (c->rx.size() < 4 + (size_t)len) break;
                std::vector<uint8_t> m(c->rx.begin() + 4, c->rx.begin() + 4 + len);
                c->rx.erase(c->rx.begin(), c->rx.begin() + 4 + len);
                handleMsg(c, m);
            }
        }
        for (size_t i = 0; i < conns.size();) {
            if (conns[i]->dead) { dropConn(conns[i]); conns.erase(conns.begin() + i); }
            else i++;
        }
    }
}
