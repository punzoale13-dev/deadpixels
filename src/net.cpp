#include "net.hpp"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <random>
#include <thread>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <winhttp.h>
typedef SOCKET sock_t;
typedef int SockLen;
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
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <signal.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
typedef int sock_t;
typedef socklen_t SockLen;
#define BAD_SOCK(s) ((s) < 0)
static int lastErr() { return errno; }
static bool wouldBlock(int e) { return e == EWOULDBLOCK || e == EAGAIN || e == EINPROGRESS; }
static void setNB(sock_t s) { int f = fcntl(s, F_GETFL, 0); fcntl(s, F_SETFL, f | O_NONBLOCK); }
static void closeRaw(sock_t s) { ::close(s); }
#ifdef MSG_NOSIGNAL
#define SEND_FLAGS MSG_NOSIGNAL
#else
#define SEND_FLAGS 0
#endif
#endif

namespace net {
static bool wsSendFrame(sock_t s, uint8_t opcode, const std::vector<uint8_t>& payload);

bool init() {
#ifdef _WIN32
    WSADATA d;
    return WSAStartup(MAKEWORD(2, 2), &d) == 0;
#else
    signal(SIGPIPE, SIG_IGN);
    return true;
#endif
}

void shutdown() {
#ifdef _WIN32
    WSACleanup();
#endif
}

void closeSock(intptr_t fd) {
    if (fd >= 0) closeRaw((sock_t)fd);
}

static void nodelay(sock_t s) {
    int one = 1;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char*)&one, sizeof one);
}

std::string localIP() {
    std::string res = "127.0.0.1";
    sock_t s = socket(AF_INET, SOCK_DGRAM, 0);
    if (BAD_SOCK(s)) return res;
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(80);
    inet_pton(AF_INET, "8.8.8.8", &a.sin_addr);
    if (connect(s, (sockaddr*)&a, sizeof a) == 0) {  // UDP: nessun pacchetto viene inviato
        sockaddr_in me{};
        SockLen l = sizeof me;
        if (getsockname(s, (sockaddr*)&me, &l) == 0) {
            char buf[64];
            if (inet_ntop(AF_INET, &me.sin_addr, buf, sizeof buf)) res = buf;
        }
    }
    closeRaw(s);
    return res;
}

bool listenOn(uint16_t port, intptr_t& fd) {
    sock_t s = socket(AF_INET, SOCK_STREAM, 0);
    if (BAD_SOCK(s)) return false;
    int one = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char*)&one, sizeof one);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons(port);
    if (bind(s, (sockaddr*)&a, sizeof a) != 0 || listen(s, 8) != 0) {
        closeRaw(s);
        return false;
    }
    setNB(s);
    fd = (intptr_t)s;
    return true;
}

intptr_t acceptOne(intptr_t lfd) {
    sock_t c = accept((sock_t)lfd, nullptr, nullptr);
    if (BAD_SOCK(c)) return -1;
    setNB(c);
    nodelay(c);
    return (intptr_t)c;
}

intptr_t connectBegin(const std::string& ip, uint16_t port) {
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    if (inet_pton(AF_INET, ip.c_str(), &a.sin_addr) != 1) {
        // Non e' un IP: prova a risolvere il nome (server relay con dominio).
        addrinfo hints{}, *res = nullptr;
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_STREAM;
        char ps[8];
        snprintf(ps, sizeof ps, "%u", port);
        if (getaddrinfo(ip.c_str(), ps, &hints, &res) != 0 || !res) return -1;
        a = *(sockaddr_in*)res->ai_addr;
        freeaddrinfo(res);
    }
    sock_t s = socket(AF_INET, SOCK_STREAM, 0);
    if (BAD_SOCK(s)) return -1;
    setNB(s);
    nodelay(s);
    int r = connect(s, (sockaddr*)&a, sizeof a);
    if (r != 0 && !wouldBlock(lastErr())) {
        closeRaw(s);
        return -1;
    }
    return (intptr_t)s;
}

int connectPoll(intptr_t fd) {
    fd_set w, e;
    FD_ZERO(&w);
    FD_ZERO(&e);
    FD_SET((sock_t)fd, &w);
    FD_SET((sock_t)fd, &e);
    timeval tv{0, 0};
    int r = select((int)fd + 1, nullptr, &w, &e, &tv);
    if (r == 0) return 0;
    if (r < 0) return -1;
    if (FD_ISSET((sock_t)fd, &e)) return -1;
    int err = 0;
    SockLen l = sizeof err;
    getsockopt((sock_t)fd, SOL_SOCKET, SO_ERROR, (char*)&err, &l);
    return err == 0 ? 1 : -1;
}

void Peer::send(const std::vector<uint8_t>& payload) {
    if (ws) {
        std::lock_guard<std::mutex> lk(ws->m);
        ws->txq.push_back(payload);
        return;
    }
    if (fd < 0 || dead) return;
    uint32_t n = (uint32_t)payload.size();
    for (int i = 0; i < 4; i++) tx.push_back((n >> (8 * i)) & 255);
    tx.insert(tx.end(), payload.begin(), payload.end());
    if (tx.size() > (4u << 20)) dead = true;  // client troppo lento
}

void Peer::pump() {
    if (ws) {
        if (ws->state == 3) { dead = true; return; }
        if (ws->state != 2) return;
        std::vector<std::vector<uint8_t>> out;
        { std::lock_guard<std::mutex> lk(ws->m); out.swap(ws->txq); }
        for (auto& m : out) {
            bool ok = false;
#ifdef _WIN32
            if (ws->hWs)
                ok = WinHttpWebSocketSend((HINTERNET)ws->hWs,
                        WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE,
                        m.data(), (DWORD)m.size()) == ERROR_SUCCESS;
#else
            if (ws->fd >= 0) ok = wsSendFrame((sock_t)ws->fd, 0x2, m);
#endif
            if (!ok) { ws->state = 3; dead = true; return; }
        }
        return;
    }
    if (fd < 0 || dead) return;
    while (!tx.empty()) {
        int n = (int)::send((sock_t)fd, (const char*)tx.data(), (int)tx.size(), SEND_FLAGS);
        if (n > 0) {
            tx.erase(tx.begin(), tx.begin() + n);
        } else {
            if (n < 0 && wouldBlock(lastErr())) break;
            dead = true;
            return;
        }
    }
    uint8_t buf[8192];
    for (;;) {
        int n = (int)::recv((sock_t)fd, (char*)buf, sizeof buf, 0);
        if (n > 0) {
            rx.insert(rx.end(), buf, buf + n);
        } else if (n == 0) {
            dead = true;
            break;
        } else {
            if (!wouldBlock(lastErr())) dead = true;
            break;
        }
    }
}

bool Peer::pop(std::vector<uint8_t>& m) {
    if (ws) {
        std::lock_guard<std::mutex> lk(ws->m);
        if (ws->rxq.empty()) return false;
        m = ws->rxq.front();
        ws->rxq.erase(ws->rxq.begin());
        return true;
    }
    if (rx.size() < 4) return false;
    uint32_t len = rx[0] | (rx[1] << 8) | (rx[2] << 16) | ((uint32_t)rx[3] << 24);
    if (len > (1u << 20)) { dead = true; return false; }
    if (rx.size() < 4 + (size_t)len) return false;
    m.assign(rx.begin() + 4, rx.begin() + 4 + len);
    rx.erase(rx.begin(), rx.begin() + 4 + len);
    return true;
}

void Peer::close() {
    if (ws) {
        ws->state = 3;
#ifdef _WIN32
        if (ws->hWs) { WinHttpWebSocketClose((HINTERNET)ws->hWs, WINHTTP_WEB_SOCKET_SUCCESS_CLOSE_STATUS, nullptr, 0); WinHttpCloseHandle((HINTERNET)ws->hWs); }
        if (ws->hReq) WinHttpCloseHandle((HINTERNET)ws->hReq);
        if (ws->hConn) WinHttpCloseHandle((HINTERNET)ws->hConn);
        if (ws->hSess) WinHttpCloseHandle((HINTERNET)ws->hSess);
#endif
        if (ws->fd >= 0) closeSock(ws->fd);
        ws.reset();
        fd = -1;
        dead = false;
        rx.clear(); tx.clear();
        return;
    }
    if (fd >= 0) closeSock(fd);
    fd = -1;
    dead = false;
    rx.clear();
    tx.clear();
}

static const char* B32 = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";

std::string encodeRoom(const std::string& ip, uint16_t port) {
    unsigned a = 127, b = 0, c = 0, d = 1;
    sscanf(ip.c_str(), "%u.%u.%u.%u", &a, &b, &c, &d);
    uint64_t v = ((uint64_t)(a & 255) << 40) | ((uint64_t)(b & 255) << 32) | ((uint64_t)(c & 255) << 24) |
                 ((uint64_t)(d & 255) << 16) | port;
    std::string s;
    for (int i = 0; i < 10; i++) {
        s.push_back(B32[(v >> (5 * (9 - i))) & 31]);
        if (i == 4) s.push_back('-');
    }
    return s;
}

bool decodeRoom(const std::string& code, std::string& ip, uint16_t& port) {
    uint64_t v = 0;
    int n = 0;
    for (char ch : code) {
        if (ch == '-' || ch == ' ') continue;
        ch = (char)toupper((unsigned char)ch);
        if (ch == 'O') ch = '0';
        if (ch == 'I' || ch == 'L') ch = '1';
        const char* p = strchr(B32, ch);
        if (!p || !ch) return false;
        v = (v << 5) | (uint64_t)(p - B32);
        n++;
    }
    if (n != 10) return false;
    char buf[32];
    snprintf(buf, sizeof buf, "%u.%u.%u.%u", (unsigned)((v >> 40) & 255), (unsigned)((v >> 32) & 255),
             (unsigned)((v >> 24) & 255), (unsigned)((v >> 16) & 255));
    ip = buf;
    port = (uint16_t)(v & 0xFFFF);
    return port != 0;
}

bool parseHostPort(const std::string& s, std::string& ip, uint16_t& port) {
    size_t c = s.find(':');
    ip = s.substr(0, c);
    port = 27015;
    if (c != std::string::npos) {
        int p = atoi(s.c_str() + c + 1);
        if (p <= 0 || p > 65535) return false;
        port = (uint16_t)p;
    }
    unsigned a, b, cc, d;
    char extra;
    return sscanf(ip.c_str(), "%u.%u.%u.%u%c", &a, &b, &cc, &d, &extra) == 4 && a < 256 && b < 256 && cc < 256 && d < 256;
}

// ------------------------------------------------------------ UPnP
// Mini-client UPnP IGD: scoperta SSDP, descrizione XML, SOAP
// GetExternalIPAddress + AddPortMapping. Nessuna libreria esterna.
namespace {
struct UpnpInfo {
    std::string controlURL;   // assoluta
    std::string serviceType;
    bool valid = false;
};
UpnpInfo gUpnp;
bool gUpnpMapped = false;
std::string gUpnpError;
bool gNatPmpMapped = false;
void upnpLog(const std::string& line) {
    if (FILE* f = fopen("deadpixels-upnp.log", "a")) {
        fprintf(f, "%s\n", line.c_str());
        fclose(f);
    }
}

bool httpRequest(const std::string& host, uint16_t port, const std::string& req,
                 std::string& resp, int timeoutMs = 2500) {
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    if (inet_pton(AF_INET, host.c_str(), &a.sin_addr) != 1) return false;
    sock_t s = socket(AF_INET, SOCK_STREAM, 0);
    if (BAD_SOCK(s)) return false;
    setNB(s);
    int r = connect(s, (sockaddr*)&a, sizeof a);
    if (r != 0 && !wouldBlock(lastErr())) { closeRaw(s); return false; }
    auto waitFd = [&](bool write) {
        fd_set f; FD_ZERO(&f); FD_SET(s, &f);
        timeval tv{timeoutMs / 1000, (timeoutMs % 1000) * 1000};
        return select((int)s + 1, write ? nullptr : &f, write ? &f : nullptr, nullptr, &tv) > 0;
    };
    if (!waitFd(true)) { closeRaw(s); return false; }
    int err = 0; SockLen el = sizeof err;
    getsockopt(s, SOL_SOCKET, SO_ERROR, (char*)&err, &el);
    if (err != 0) { closeRaw(s); return false; }
    size_t sent = 0;
    while (sent < req.size()) {
        int n = (int)::send(s, req.data() + sent, (int)(req.size() - sent), SEND_FLAGS);
        if (n > 0) sent += (size_t)n;
        else if (n < 0 && wouldBlock(lastErr())) { if (!waitFd(true)) { closeRaw(s); return false; } }
        else { closeRaw(s); return false; }
    }
    resp.clear();
    for (;;) {
        if (!waitFd(false)) break;
        char buf[4096];
        int n = (int)::recv(s, buf, sizeof buf, 0);
        if (n > 0) resp.append(buf, buf + n);
        else break;
        if (resp.size() > (1u << 20)) break;
    }
    closeRaw(s);
    return !resp.empty();
}
bool parseURL(const std::string& url, std::string& host, uint16_t& port, std::string& path) {
    size_t p = url.find("://");
    if (p == std::string::npos) return false;
    size_t h0 = p + 3, h1 = url.find('/', h0);
    std::string hp = url.substr(h0, (h1 == std::string::npos ? url.size() : h1) - h0);
    path = h1 == std::string::npos ? "/" : url.substr(h1);
    size_t c = hp.rfind(':');
    if (c != std::string::npos) {
        host = hp.substr(0, c);
        port = (uint16_t)atoi(hp.c_str() + c + 1);
    } else { host = hp; port = 80; }
    return !host.empty() && port != 0;
}
std::string xmlTag(const std::string& xml, const std::string& tag, size_t from = 0) {
    std::string open = "<" + tag + ">", close = "</" + tag + ">";
    size_t a = xml.find(open, from);
    if (a == std::string::npos) return "";
    a += open.size();
    size_t b = xml.find(close, a);
    if (b == std::string::npos) return "";
    std::string v = xml.substr(a, b - a);
    size_t s0 = v.find_first_not_of(" \t\r\n"), s1 = v.find_last_not_of(" \t\r\n");
    return s0 == std::string::npos ? "" : v.substr(s0, s1 - s0 + 1);
}
bool soapCall(const std::string& action, const std::string& args, std::string& resp) {
    std::string host, path;
    uint16_t port;
    if (!parseURL(gUpnp.controlURL, host, port, path)) return false;
    std::string body =
        "<?xml version=\"1.0\"?><s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
        "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:" + action +
        " xmlns:u=\"" + gUpnp.serviceType + "\">" + args + "</u:" + action + "></s:Body></s:Envelope>";
    std::string req = "POST " + path + " HTTP/1.1\r\nHost: " + host + ":" + std::to_string(port) +
                      "\r\nContent-Type: text/xml; charset=\"utf-8\"\r\nContent-Length: " +
                      std::to_string(body.size()) + "\r\nSOAPAction: \"" + gUpnp.serviceType + "#" + action +
                      "\"\r\nConnection: close\r\n\r\n" + body;
    return httpRequest(host, port, req, resp) && resp.find("200") != std::string::npos &&
           resp.find("Fault") == std::string::npos;
}
bool upnpDiscover() {
    if (gUpnp.valid) return true;
    const char* targets[] = {
        "urn:schemas-upnp-org:device:InternetGatewayDevice:1",
        "urn:schemas-upnp-org:device:InternetGatewayDevice:2",
        "urn:schemas-upnp-org:service:WANIPConnection:1",
        "urn:schemas-upnp-org:service:WANIPConnection:2",
        "urn:schemas-upnp-org:service:WANPPPConnection:1",
        "upnp:rootdevice",
        "ssdp:all",
    };
    sock_t s = socket(AF_INET, SOCK_DGRAM, 0);
    if (BAD_SOCK(s)) { gUpnpError = "socket UDP non disponibile"; return false; }
    setNB(s);
    {   // Esci dall'interfaccia LAN: su Windows con piu' schede (VPN, VM)
        // il multicast altrimenti puo' partire dalla scheda sbagliata.
        sockaddr_in me{};
        me.sin_family = AF_INET;
        me.sin_port = 0;
        if (inet_pton(AF_INET, localIP().c_str(), &me.sin_addr) == 1) {
            bind(s, (sockaddr*)&me, sizeof me);
            setsockopt(s, IPPROTO_IP, IP_MULTICAST_IF, (const char*)&me.sin_addr, sizeof me.sin_addr);
        }
        int ttl = 2;
        setsockopt(s, IPPROTO_IP, IP_MULTICAST_TTL, (const char*)&ttl, sizeof ttl);
    }
    sockaddr_in dst{};
    dst.sin_family = AF_INET;
    dst.sin_port = htons(1900);
    inet_pton(AF_INET, "239.255.255.250", &dst.sin_addr);
    if (const char* t = getenv("DP_UPNP_TARGET")) {  // solo per test
        std::string ip; uint16_t pp;
        if (parseHostPort(t, ip, pp)) { inet_pton(AF_INET, ip.c_str(), &dst.sin_addr); dst.sin_port = htons(pp); }
    }
    upnpLog("SSDP: ricerca router da " + localIP());
    for (int round = 0; round < 2; round++)
        for (const char* t : targets) {
            std::string m = "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\n"
                            "MAN: \"ssdp:discover\"\r\nMX: 2\r\nST: " + std::string(t) + "\r\n\r\n";
            int sent = (int)::sendto(s, m.data(), (int)m.size(), 0, (sockaddr*)&dst, sizeof dst);
            if (sent < 0) upnpLog("SSDP: invio fallito, errore " + std::to_string(lastErr()));
        }
    std::string location;
    if (const char* loc = getenv("DP_UPNP_LOCATION")) location = loc;  // solo per test
    for (int i = 0; i < 30 && location.empty(); i++) {
        fd_set f; FD_ZERO(&f); FD_SET(s, &f);
        timeval tv{0, 100000};
        if (select((int)s + 1, &f, nullptr, nullptr, &tv) <= 0) continue;
        char buf[4096];
        int n = (int)::recv(s, buf, sizeof buf - 1, 0);
        if (n <= 0) continue;
        buf[n] = 0;
        std::string resp(buf);
        upnpLog("SSDP: risposta ricevuta (" + std::to_string(n) + " byte)");
        std::string low = resp;
        for (char& c : low) c = (char)tolower((unsigned char)c);
        size_t p = low.find("location:");
        if (p == std::string::npos) continue;
        size_t e = resp.find_first_of("\r\n", p);
        location = resp.substr(p + 9, e - p - 9);
        size_t s0 = location.find_first_not_of(" \t");
        if (s0 != std::string::npos) location = location.substr(s0);
    }
    closeRaw(s);
    if (location.empty()) {
        gUpnpError = "il router non risponde (UPnP spento?)";
        upnpLog("SSDP: nessuna risposta dal router");
        return false;
    }
    upnpLog("SSDP: descrizione router a " + location);
    std::string host, path;
    uint16_t port;
    if (!parseURL(location, host, port, path)) return false;
    std::string xml;
    if (!httpRequest(host, port,
                     "GET " + path + " HTTP/1.1\r\nHost: " + host + "\r\nConnection: close\r\n\r\n", xml)) {
        gUpnpError = "router trovato ma descrizione UPnP illeggibile";
        return false;
    }
    // Cerca il servizio WANIPConnection / WANPPPConnection nella descrizione.
    size_t from = 0;
    for (;;) {
        size_t svc = xml.find("<service>", from);
        if (svc == std::string::npos) break;
        size_t end = xml.find("</service>", svc);
        std::string block = xml.substr(svc, (end == std::string::npos ? xml.size() : end) - svc);
        std::string type = xmlTag(block, "serviceType");
        if (type.find("WANIPConnection") != std::string::npos ||
            type.find("WANPPPConnection") != std::string::npos) {
            std::string ctrl = xmlTag(block, "controlURL");
            if (ctrl.empty()) break;
            if (ctrl.rfind("http", 0) != 0) {
                std::string base = xmlTag(xml, "URLBase");
                if (!base.empty()) {
                    if (base.back() == '/' && ctrl.front() == '/') base.pop_back();
                    ctrl = base + ctrl;
                } else {
                    ctrl = "http://" + host + ":" + std::to_string(port) +
                           (ctrl.front() == '/' ? ctrl : "/" + ctrl);
                }
            }
            gUpnp.controlURL = ctrl;
            gUpnp.serviceType = type;
            gUpnp.valid = true;
            return true;
        }
        from = svc + 9;
    }
    gUpnpError = "il router non espone il servizio WAN UPnP";
    return false;
}
bool isPrivateIP(const std::string& ip) {
    unsigned a = 0, b = 0;
    if (sscanf(ip.c_str(), "%u.%u", &a, &b) != 2) return true;
    return a == 10 || a == 127 || (a == 172 && b >= 16 && b <= 31) ||
           (a == 192 && b == 168) || (a == 100 && b >= 64 && b <= 127) || a == 0;
}
}  // namespace

bool natPmpMapPort(uint16_t port, std::string& externalIP);  // sotto
namespace {
bool natPmpRequest(const std::string& gw, const uint8_t* req, int reqLen, uint8_t* resp, int respLen);
std::string gatewayGuess();
}  // namespace

bool upnpMapPort(uint16_t port, std::string& externalIP) {
    gUpnpError.clear();
    if (!upnpDiscover()) return natPmpMapPort(port, externalIP);
    std::string resp;
    if (!soapCall("GetExternalIPAddress", "", resp)) {
        gUpnpError = "il router rifiuta le richieste UPnP";
        return natPmpMapPort(port, externalIP);
    }
    externalIP = xmlTag(resp, "NewExternalIPAddress");
    if (externalIP.empty() || isPrivateIP(externalIP)) {
        gUpnpError = "IP esterno privato (" + externalIP + "): CGNAT o doppio NAT";
        return false;
    }
    std::string args =
        "<NewRemoteHost></NewRemoteHost><NewExternalPort>" + std::to_string(port) +
        "</NewExternalPort><NewProtocol>TCP</NewProtocol><NewInternalPort>" + std::to_string(port) +
        "</NewInternalPort><NewInternalClient>" + localIP() +
        "</NewInternalClient><NewEnabled>1</NewEnabled>"
        "<NewPortMappingDescription>DEAD PIXELS</NewPortMappingDescription>"
        "<NewLeaseDuration>3600</NewLeaseDuration>";
    upnpLog("UPnP: IP esterno " + externalIP + ", apro TCP " + std::to_string(port));
    if (!soapCall("AddPortMapping", args, resp)) {
        upnpLog("UPnP: AddPortMapping rifiutata: " + resp.substr(0, 300));
        gUpnpError = "il router ha rifiutato l'apertura della porta";
        return natPmpMapPort(port, externalIP);
    }
    gUpnpMapped = true;
    upnpLog("UPnP: porta aperta");
    return true;
}
std::string upnpLastError() { return gUpnpError; }
void upnpUnmapPort(uint16_t port) {
    if (gNatPmpMapped) {
        uint8_t m[12] = {0, 2, 0, 0, (uint8_t)(port >> 8), (uint8_t)port, 0, 0, 0, 0, 0, 0};
        uint8_t resp[16] = {0};
        natPmpRequest(gatewayGuess(), m, 12, resp, 16);
        gNatPmpMapped = false;
    }
    if (!gUpnp.valid || !gUpnpMapped) return;
    std::string resp;
    soapCall("DeletePortMapping",
             "<NewRemoteHost></NewRemoteHost><NewExternalPort>" + std::to_string(port) +
                 "</NewExternalPort><NewProtocol>TCP</NewProtocol>",
             resp);
    gUpnpMapped = false;
}
// NAT-PMP (fallback se UPnP non risponde): molti router lo supportano.
namespace {
bool natPmpRequest(const std::string& gw, const uint8_t* req, int reqLen,
                   uint8_t* resp, int respLen) {
    sock_t s = socket(AF_INET, SOCK_DGRAM, 0);
    if (BAD_SOCK(s)) return false;
    setNB(s);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(5351);
    inet_pton(AF_INET, gw.c_str(), &a.sin_addr);
    bool ok = false;
    for (int i = 0; i < 4 && !ok; i++) {
        ::sendto(s, (const char*)req, reqLen, 0, (sockaddr*)&a, sizeof a);
        fd_set f; FD_ZERO(&f); FD_SET(s, &f);
        timeval tv{0, 400000};
        if (select((int)s + 1, &f, nullptr, nullptr, &tv) > 0) {
            int n = (int)::recv(s, (char*)resp, respLen, 0);
            ok = n >= respLen;
        }
    }
    closeRaw(s);
    return ok;
}
std::string gatewayGuess() {
    std::string ip = localIP();
    size_t d = ip.rfind('.');
    return d == std::string::npos ? "192.168.1.1" : ip.substr(0, d + 1) + "1";
}
}  // namespace
bool natPmpMapPort(uint16_t port, std::string& externalIP) {
    std::string gw = gatewayGuess();
    uint8_t req[12] = {0, 0};
    uint8_t resp[16] = {0};
    if (!natPmpRequest(gw, req, 2, resp, 12) || resp[0] != 0 || resp[1] != 128 ||
        resp[2] != 0 || resp[3] != 0)
        return false;
    char buf[32];
    snprintf(buf, sizeof buf, "%u.%u.%u.%u", resp[8], resp[9], resp[10], resp[11]);
    externalIP = buf;
    if (isPrivateIP(externalIP)) {
        gUpnpError = "IP esterno privato (" + externalIP + "): CGNAT o doppio NAT";
        return false;
    }
    uint8_t m[12] = {0, 2, 0, 0,
                     (uint8_t)(port >> 8), (uint8_t)port,
                     (uint8_t)(port >> 8), (uint8_t)port,
                     0, 0, 0x0E, 0x10};  // lifetime 3600s
    if (!natPmpRequest(gw, m, 12, resp, 16) || resp[1] != 130 || resp[2] != 0 || resp[3] != 0)
        return false;
    gNatPmpMapped = true;
    gUpnpError.clear();
    return true;
}


// ---------------------------------------------------------- WebSocket
// Trasporto per il relay online su servizi web gratuiti (Render ecc.):
// ogni messaggio del protocollo relay = un frame binario WebSocket.
// Su Windows usa WinHTTP (gestisce TLS per wss://); altrove ws:// semplice.

static bool parseWsUrl(const std::string& url, bool& tls, std::string& host,
                       uint16_t& port, std::string& path) {
    std::string rest;
    if (url.rfind("wss://", 0) == 0) { tls = true; port = 443; rest = url.substr(6); }
    else if (url.rfind("ws://", 0) == 0) { tls = false; port = 80; rest = url.substr(5); }
    else return false;
    size_t slash = rest.find('/');
    std::string hostport = slash == std::string::npos ? rest : rest.substr(0, slash);
    path = slash == std::string::npos ? "/" : rest.substr(slash);
    size_t colon = hostport.rfind(':');
    if (colon != std::string::npos) {
        host = hostport.substr(0, colon);
        port = (uint16_t)atoi(hostport.c_str() + colon + 1);
    } else host = hostport;
    return !host.empty() && port > 0;
}

static std::string b64(const uint8_t* d, size_t n) {
    static const char* T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string o;
    for (size_t i = 0; i < n; i += 3) {
        unsigned v = d[i] << 16;
        if (i + 1 < n) v |= d[i + 1] << 8;
        if (i + 2 < n) v |= d[i + 2];
        o += T[(v >> 18) & 63];
        o += T[(v >> 12) & 63];
        o += i + 1 < n ? T[(v >> 6) & 63] : '=';
        o += i + 2 < n ? T[v & 63] : '=';
    }
    return o;
}

static bool sendAllRaw(sock_t s, const uint8_t* d, size_t n) {
    while (n) {
        int r = (int)::send(s, (const char*)d, (int)n, SEND_FLAGS);
        if (r <= 0) return false;
        d += r; n -= (size_t)r;
    }
    return true;
}
static bool recvExactRaw(sock_t s, uint8_t* d, size_t n) {
    while (n) {
        int r = (int)::recv(s, (char*)d, (int)n, 0);
        if (r <= 0) return false;
        d += r; n -= (size_t)r;
    }
    return true;
}

// Frame client->server (mascherato, come richiede il protocollo WS).
static bool wsSendFrame(sock_t s, uint8_t opcode, const std::vector<uint8_t>& payload) {
    std::vector<uint8_t> f;
    f.push_back(0x80 | opcode);
    size_t n = payload.size();
    if (n < 126) f.push_back(0x80 | (uint8_t)n);
    else if (n < 65536) { f.push_back(0x80 | 126); f.push_back((n >> 8) & 255); f.push_back(n & 255); }
    else {
        f.push_back(0x80 | 127);
        for (int i = 7; i >= 0; i--) f.push_back((uint8_t)((uint64_t)n >> (8 * i)));
    }
    uint8_t mask[4] = {0x5A, 0x3C, 0x91, 0x07};
    f.insert(f.end(), mask, mask + 4);
    for (size_t i = 0; i < n; i++) f.push_back(payload[i] ^ mask[i % 4]);
    return sendAllRaw(s, f.data(), f.size());
}

static void wsPlainThread(std::shared_ptr<WsShared> sh, std::string host, uint16_t port, std::string path) {
    // Risolvi e connetti (bloccante, con timeout: Render puo' impiegare ~1 min a svegliarsi).
    addrinfo hints{}; hints.ai_family = AF_INET; hints.ai_socktype = SOCK_STREAM;
    addrinfo* res = nullptr;
    char portStr[8]; snprintf(portStr, sizeof portStr, "%u", port);
    if (getaddrinfo(host.c_str(), portStr, &hints, &res) != 0 || !res) { sh->state = 3; return; }
    sock_t s = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (BAD_SOCK(s)) { freeaddrinfo(res); sh->state = 3; return; }
#ifdef _WIN32
    DWORD tv = 90000; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tv, sizeof tv);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char*)&tv, sizeof tv);
#else
    timeval tv{90, 0}; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
#endif
    if (::connect(s, res->ai_addr, (SockLen)res->ai_addrlen) != 0) {
        freeaddrinfo(res); closeRaw(s); sh->state = 3; return;
    }
    freeaddrinfo(res);
    sh->fd = (intptr_t)s;
    uint8_t keyRaw[16];
    std::mt19937 rng((unsigned)std::chrono::steady_clock::now().time_since_epoch().count());
    for (auto& b : keyRaw) b = (uint8_t)rng();
    std::string req = "GET " + path + " HTTP/1.1\r\nHost: " + host + "\r\n"
        "Upgrade: websocket\r\nConnection: Upgrade\r\n"
        "Sec-WebSocket-Key: " + b64(keyRaw, 16) + "\r\nSec-WebSocket-Version: 13\r\n\r\n";
    if (!sendAllRaw(s, (const uint8_t*)req.data(), req.size())) { sh->state = 3; return; }
    std::string resp;
    char buf[1024];
    while (resp.find("\r\n\r\n") == std::string::npos && resp.size() < 8192) {
        int r = (int)::recv(s, buf, sizeof buf, 0);
        if (r <= 0) { sh->state = 3; return; }
        resp.append(buf, (size_t)r);
    }
    if (resp.find(" 101") == std::string::npos) { sh->state = 3; return; }
    sh->state = 2;
    std::vector<uint8_t> frag;
    while (sh->state == 2) {
        uint8_t head[2];
        if (!recvExactRaw(s, head, 2)) break;
        bool fin = head[0] & 0x80;
        uint8_t opcode = head[0] & 0x0F;
        uint64_t len = head[1] & 0x7F;
        if (len == 126) { uint8_t e[2]; if (!recvExactRaw(s, e, 2)) break; len = (e[0] << 8) | e[1]; }
        else if (len == 127) {
            uint8_t e[8]; if (!recvExactRaw(s, e, 8)) break;
            len = 0; for (int i = 0; i < 8; i++) len = (len << 8) | e[i];
        }
        if (len > (1u << 20)) break;
        std::vector<uint8_t> payload((size_t)len);
        if (len && !recvExactRaw(s, payload.data(), (size_t)len)) break;
        if (opcode == 0x8) break;                       // close
        if (opcode == 0x9) { wsSendFrame(s, 0xA, payload); continue; }  // ping->pong
        if (opcode == 0x1 || opcode == 0x2 || opcode == 0x0) {
            frag.insert(frag.end(), payload.begin(), payload.end());
            if (fin) {
                std::lock_guard<std::mutex> lk(sh->m);
                sh->rxq.push_back(frag);
                frag.clear();
            }
        }
    }
    if (sh->state == 2) sh->state = 3;
}

#ifdef _WIN32
static std::wstring widen(const std::string& s) { return std::wstring(s.begin(), s.end()); }

static void wsWinThread(std::shared_ptr<WsShared> sh, bool tls, std::string host,
                        uint16_t port, std::string path) {
    HINTERNET sess = WinHttpOpen(L"DEAD PIXELS", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                 WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!sess) { sh->state = 3; return; }
    // Timeout lunghi: il relay gratuito puo' impiegare ~1 minuto a svegliarsi.
    WinHttpSetTimeouts(sess, 90000, 90000, 90000, 90000);
    HINTERNET conn = WinHttpConnect(sess, widen(host).c_str(), port, 0);
    if (!conn) { WinHttpCloseHandle(sess); sh->state = 3; return; }
    DWORD flags = tls ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET req = WinHttpOpenRequest(conn, L"GET", widen(path).c_str(), nullptr,
                                       WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!req) { WinHttpCloseHandle(conn); WinHttpCloseHandle(sess); sh->state = 3; return; }
    DWORD upgrade = WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET;
    BOOL ok = WinHttpSetOption(req, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, nullptr, 0);
    (void)upgrade;
    ok = ok && WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                                  WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
    ok = ok && WinHttpReceiveResponse(req, nullptr);
    HINTERNET ws = ok ? WinHttpWebSocketCompleteUpgrade(req, 0) : nullptr;
    if (!ws) {
        WinHttpCloseHandle(req); WinHttpCloseHandle(conn); WinHttpCloseHandle(sess);
        sh->state = 3; return;
    }
    sh->hSess = sess; sh->hConn = conn; sh->hReq = req; sh->hWs = ws;
    sh->state = 2;
    std::vector<uint8_t> frag;
    uint8_t buf[8192];
    while (sh->state == 2) {
        DWORD got = 0;
        WINHTTP_WEB_SOCKET_BUFFER_TYPE type;
        DWORD r = WinHttpWebSocketReceive(ws, buf, sizeof buf, &got, &type);
        if (r != ERROR_SUCCESS) break;
        if (type == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE) break;
        if (type == WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE ||
            type == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE ||
            type == WINHTTP_WEB_SOCKET_BINARY_FRAGMENT_BUFFER_TYPE ||
            type == WINHTTP_WEB_SOCKET_UTF8_FRAGMENT_BUFFER_TYPE) {
            frag.insert(frag.end(), buf, buf + got);
            if (type == WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE ||
                type == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE) {
                std::lock_guard<std::mutex> lk(sh->m);
                sh->rxq.push_back(frag);
                frag.clear();
            }
        }
    }
    if (sh->state == 2) sh->state = 3;
}
#endif  // _WIN32

bool Peer::wsConnect(const std::string& url) {
    bool tls; std::string host, path; uint16_t port;
    if (!parseWsUrl(url, tls, host, port, path)) return false;
    close();
    ws = std::make_shared<WsShared>();
    ws->state = 1;
    fd = 1;  // sentinella: trasporto WS attivo
    dead = false;
    auto sh = ws;
#ifdef _WIN32
    std::thread([sh, tls, host, port, path] { wsWinThread(sh, tls, host, port, path); }).detach();
#else
    if (tls) { ws->state = 3; return true; }  // wss richiede Windows (WinHTTP)
    std::thread([sh, host, port, path] { wsPlainThread(sh, host, port, path); }).detach();
#endif
    return true;
}


}  // namespace net
