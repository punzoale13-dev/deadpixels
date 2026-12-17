#!/usr/bin/env python3
"""DEAD PIXELS - relay WebSocket per hosting gratuito (Render).

Stesso protocollo del relay TCP (src/relay.cpp), ma ogni messaggio viaggia
come frame binario WebSocket: cosi' puo' girare su servizi web gratuiti
che accettano solo HTTP/WebSocket sulla porta 443.

Solo libreria standard Python: nessuna dipendenza da installare.
Avvio:  python3 relay_ws.py        (porta da $PORT, default 10000)
"""
import base64
import hashlib
import os
import random
import socket
import struct
import threading

CODE_ALPHABET = "ABCDEFGHJKMNPQRSTUVWXYZ23456789"  # niente caratteri ambigui
rooms = {}          # codice -> {"host": Conn, "clients": {slot: Conn}}
rooms_lock = threading.Lock()


def make_code():
    while True:
        code = "".join(random.choice(CODE_ALPHABET) for _ in range(6))
        if code not in rooms:
            return code


class Conn:
    def __init__(self, sock):
        self.sock = sock
        self.send_lock = threading.Lock()
        self.room = None    # codice stanza
        self.slot = 0       # 0 = host, 1..4 = client
        self.alive = True

    def send_msg(self, payload: bytes):
        """Invia un messaggio del protocollo relay come frame binario WS."""
        frame = bytearray([0x82])  # FIN + binary
        n = len(payload)
        if n < 126:
            frame.append(n)
        elif n < 65536:
            frame.append(126)
            frame += struct.pack(">H", n)
        else:
            frame.append(127)
            frame += struct.pack(">Q", n)
        frame += payload
        with self.send_lock:
            try:
                self.sock.sendall(bytes(frame))
            except OSError:
                self.alive = False

    def send_ping(self):
        with self.send_lock:
            try:
                self.sock.sendall(b"\x89\x00")
            except OSError:
                self.alive = False


def recv_exact(sock, n):
    data = b""
    while len(data) < n:
        chunk = sock.recv(n - len(data))
        if not chunk:
            return None
        data += chunk
    return data


def read_frame(conn):
    """Legge un frame WebSocket. Ritorna (opcode, payload) o None se chiuso."""
    head = recv_exact(conn.sock, 2)
    if head is None:
        return None
    fin = head[0] & 0x80
    opcode = head[0] & 0x0F
    masked = head[1] & 0x80
    length = head[1] & 0x7F
    if length == 126:
        ext = recv_exact(conn.sock, 2)
        if ext is None:
            return None
        length = struct.unpack(">H", ext)[0]
    elif length == 127:
        ext = recv_exact(conn.sock, 8)
        if ext is None:
            return None
        length = struct.unpack(">Q", ext)[0]
    if length > 1 << 20:
        return None
    mask = recv_exact(conn.sock, 4) if masked else b"\x00" * 4
    if mask is None:
        return None
    payload = recv_exact(conn.sock, length) if length else b""
    if payload is None:
        return None
    if masked:
        payload = bytes(b ^ mask[i % 4] for i, b in enumerate(payload))
    if not fin:  # messaggio frammentato: accumula fino al frame finale
        parts = [payload]
        while True:
            nxt = read_frame(conn)
            if nxt is None:
                return None
            op2, p2 = nxt
            if op2 == 0x0:
                parts.append(p2)
                return opcode, b"".join(parts)
            if op2 == 0x8:
                return None
    return opcode, payload


def handle_message(conn, msg):
    if not msg:
        return
    kind = msg[0]
    if kind == 1 and conn.room is None:  # crea stanza
        with rooms_lock:
            code = make_code()
            rooms[code] = {"host": conn, "clients": {}}
            conn.room, conn.slot = code, 0
        conn.send_msg(b"\x02" + code.encode())
        print(f"Stanza {code} creata", flush=True)
    elif kind == 3 and conn.room is None and len(msg) >= 7:  # entra con codice
        code = msg[1:7].decode("ascii", "ignore").upper()
        with rooms_lock:
            room = rooms.get(code)
            slot = 0
            if room:
                for s in range(1, 5):
                    if s not in room["clients"]:
                        slot = s
                        break
            if room and slot:
                room["clients"][slot] = conn
                conn.room, conn.slot = code, slot
                host = room["host"]
            else:
                host = None
        if host:
            conn.send_msg(bytes([4, 1, slot]))
            host.send_msg(bytes([5, slot]))
            print(f"Client {slot} entrato in {code}", flush=True)
        else:
            conn.send_msg(bytes([4, 0, 0]))
            conn.alive = False
    elif kind == 7 and conn.room:  # inoltro messaggi di gioco
        with rooms_lock:
            room = rooms.get(conn.room)
            if not room:
                return
            if conn.slot == 0:  # host -> client: [7][slot][msg]
                if len(msg) >= 2:
                    target = room["clients"].get(msg[1])
                    if target:
                        target.send_msg(b"\x07" + msg[2:])
            else:               # client -> host: [7][msg]
                room["host"].send_msg(bytes([7, conn.slot]) + msg[1:])


def disconnect(conn):
    if not conn.room:
        return
    with rooms_lock:
        room = rooms.pop(conn.room, None) if conn.slot == 0 else rooms.get(conn.room)
        if conn.slot != 0 and room:
            room["clients"].pop(conn.slot, None)
            host = room["host"]
        else:
            host = None
        clients = list(room["clients"].values()) if room and conn.slot == 0 else []
    if conn.slot == 0:
        for c in clients:
            c.alive = False
            try:
                c.sock.close()
            except OSError:
                pass
        print(f"Stanza {conn.room} chiusa", flush=True)
    elif host:
        host.send_msg(bytes([6, conn.slot]))
    conn.room = None


def ws_handshake(sock, request):
    key = None
    for line in request.split("\r\n"):
        if line.lower().startswith("sec-websocket-key:"):
            key = line.split(":", 1)[1].strip()
    if not key:
        return False
    accept = base64.b64encode(
        hashlib.sha1((key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").encode()).digest()
    ).decode()
    resp = (
        "HTTP/1.1 101 Switching Protocols\r\n"
        "Upgrade: websocket\r\n"
        "Connection: Upgrade\r\n"
        f"Sec-WebSocket-Accept: {accept}\r\n\r\n"
    )
    sock.sendall(resp.encode())
    return True


def serve_client(sock, addr):
    conn = Conn(sock)
    try:
        sock.settimeout(30)
        request = b""
        while b"\r\n\r\n" not in request and len(request) < 16384:
            chunk = sock.recv(4096)
            if not chunk:
                return
            request += chunk
        text = request.decode("latin-1")
        if "upgrade: websocket" not in text.lower():
            body = b"DEAD PIXELS relay attivo. Collega il gioco a wss:// questo indirizzo."
            sock.sendall(b"HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\n"
                         b"Content-Length: " + str(len(body)).encode() + b"\r\n\r\n" + body)
            return
        if not ws_handshake(sock, text):
            return
        sock.settimeout(45)  # ping periodici per tenere viva la connessione
        while conn.alive:
            try:
                frame = read_frame(conn)
            except socket.timeout:
                conn.send_ping()
                continue
            if frame is None:
                break
            opcode, payload = frame
            if opcode == 0x8:      # close
                break
            if opcode == 0x9:      # ping -> pong
                with conn.send_lock:
                    sock.sendall(b"\x8a" + bytes([len(payload)]) + payload)
                continue
            if opcode in (0x1, 0x2):
                handle_message(conn, payload)
    except OSError:
        pass
    finally:
        disconnect(conn)
        try:
            sock.close()
        except OSError:
            pass


def main():
    port = int(os.environ.get("PORT", "10000"))
    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind(("0.0.0.0", port))
    srv.listen(64)
    print(f"DEAD PIXELS relay WebSocket in ascolto sulla porta {port}", flush=True)
    while True:
        sock, addr = srv.accept()
        threading.Thread(target=serve_client, args=(sock, addr), daemon=True).start()


if __name__ == "__main__":
    main()
