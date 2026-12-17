#!/bin/bash
# Installa il relay DEAD PIXELS su una VM Ubuntu (es. Oracle Cloud Always Free).
# Uso sulla VM:  bash setup-relay.sh
# Richiede relay.cpp nella stessa cartella (o in ../src/relay.cpp).
set -e
SRC="relay.cpp"
[ -f "$SRC" ] || SRC="../src/relay.cpp"
sudo apt-get update -y
sudo apt-get install -y g++
g++ -O2 -std=c++17 "$SRC" -o /tmp/deadpixels-relay
sudo install -m 755 /tmp/deadpixels-relay /usr/local/bin/deadpixels-relay
sudo tee /etc/systemd/system/deadpixels-relay.service > /dev/null <<'UNIT'
[Unit]
Description=DEAD PIXELS relay stanze online
After=network.target
[Service]
ExecStart=/usr/local/bin/deadpixels-relay 27016
Restart=always
RestartSec=3
DynamicUser=yes
[Install]
WantedBy=multi-user.target
UNIT
sudo systemctl daemon-reload
sudo systemctl enable --now deadpixels-relay
# Firewall locale della VM (oltre alla regola di ingresso nel pannello cloud)
sudo iptables -I INPUT 6 -p tcp --dport 27016 -j ACCEPT 2>/dev/null || true
sudo netfilter-persistent save 2>/dev/null || true
sleep 1
sudo systemctl --no-pager status deadpixels-relay | head -n 5
echo "Relay attivo sulla porta 27016. Nel gioco: Impostazioni > Server stanze = IP_PUBBLICO_VM:27016"
