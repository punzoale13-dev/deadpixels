# DEAD PIXELS — survival co-op 3D in terza persona, stile 16 bit (C++17 + raylib)

Sopravvivi il maggior numero di giorni su un'isola infestata da zombie, da solo oppure in cooperativa fino a 5 giocatori.
Il terreno e le case sono geometrici 3D; giocatori e zombie usano gli sprite 16-bit originali, animati e inseriti
nello spazio tridimensionale come billboard verticali. La telecamera è orbitale in terza persona, con mouse-look centrato,
limiti verticali e collisione contro i muri. Il rendering interno a 480x270 e il filtro "nearest" conservano il look SNES.
Le case hanno interni esplorabili con tetto rimosso in visuale quando si entra.

## Compilare
Servono un compilatore C++17 e CMake. raylib 5.x viene scaricata automaticamente se non installata.

    cmake -S . -B build
    cmake --build build --config Release
    ./build/deadpixels            (Windows: build\Release\deadpixels.exe)

Linux: prima `sudo apt install build-essential cmake libx11-dev libxrandr-dev libxi-dev libxcursor-dev libxinerama-dev libgl1-mesa-dev`.

## Multiplayer
* "Crea stanza" -> **il tuo PC diventa il server** della partita (host autoritativo) e la lobby mostra il
  **codice stanza**. Il gioco prova ad aprire la porta TCP 27015 sul router via **UPnP**: se riesce, la lobby
  dice "Porta aperta via UPnP" e il codice (con il tuo IP pubblico) vale anche su internet, senza configurare
  nulla a mano. Se UPnP e' spento sul router o sei dietro CGNAT, il codice vale per la rete di casa;
  per internet apri TCP 27015 sul router o usa una VPN (Tailscale, ZeroTier, Radmin).
  Nella lobby l'owner clicca sulla mappa per scegliere lo **spawn** (o "Nuova mappa") e preme AVVIA.
  Chi entra dopo l'avvio si unisce comunque alla partita in corso. Alla chiusura della stanza la
  mappatura UPnP viene rimossa.
* "Unisciti con codice" -> inserisci il codice stanza ed entri.
* Alternativa con **server relay**: impostando un indirizzo in Impostazioni > Server stanze, "Crea stanza"
  apre la stanza sul relay con un **codice breve di 6 caratteri** (es. `K7PX2Q`) valido da qualsiasi rete,
  senza UPnP ne' porte aperte (host e client si collegano in uscita al relay).
* Il server relay e' il programma `deadpixels-relay` (sorgente `src/relay.cpp`, compilato insieme al gioco).
  Va eseguito su una macchina con IP pubblico (es. un piccolo VPS):
  `g++ -O2 -std=c++17 src/relay.cpp -o deadpixels-relay && ./deadpixels-relay 27016`
  Poi nel gioco, **Impostazioni > Server stanze**, imposta `indirizzo:27016` di quella macchina
  (accetta anche un nome di dominio). Tutti i giocatori devono avere lo stesso indirizzo impostato.
  Per provare il flusso in locale: esegui il relay sul tuo PC e imposta `127.0.0.1:27016`.
* Lasciando vuoto "Server stanze" (default) l'host e' il PC di chi crea la stanza, con apertura porta UPnP.
  In "Unisciti" un codice lungo o `IP:porta` usa sempre la connessione diretta al PC host.
* Architettura: l'host resta autoritativo (zombie, loot, danni); il relay inoltra solo i messaggi.

## Controlli
WASD muovi rispetto alla visuale · SHIFT corri · mouse ruota la telecamera (nessun puntatore fisso al centro) · TAB libera il puntatore per cliccare nell’interfaccia · con il Fucile selezionato, tieni premuto DX per mirare: compare il mirino al centro, la visuale zooma leggermente, ti muovi piu' piano e il colpo e' quasi perfettamente dritto · DX o F usa gli altri oggetti
E entra/esci dalle case (dentro E cerca provviste), interagisce con casse e cespugli
1-8 / rotella seleziona (SHIFT+numero = riga 2) · C apre il crafting · H apre il tutorial facoltativo
Q lascia lo slot · T o Invio chat/comandi · ESC pausa

## Comandi chat (teletrasporto con permessi)
    /tp <nome>        vai dal giocatore        /tphere <nome>   porta il giocatore da te
    /tpa  /tpd        accetta / rifiuta (o tasti Y / N)
    /perm ask|all|none  chi puo' teletrasportarsi da/verso di te (default: ask)
    /list  /spawn  /help        /setspawn (solo owner: sposta lo spawn dove ti trovi)
Cooldown teletrasporto: 30 s.

## Gameplay in breve
* Barre: vita, **fame** (cala col tempo; a 0 perdi vita), stamina. Cibo: bacche (cespugli), scatolette (case).
* Entra nelle case per esplorare gli interni e cercare provviste (ogni casa si ricarica ogni 2 giorni). Taglia alberi e rompi rocce per ottenere materiali.
* Il crafting consente di preparare oggetti di supporto alla sopravvivenza, come bende, falò e barricate.
* Il tutorial è facoltativo: premi H durante la partita per aprire la guida interattiva; usa le frecce o i pulsanti per avanzare.
* Di notte i nemici sono piu' numerosi. Da giorno 3 compaiono i corridori, da 5 i bruti;
  ogni 5 giorni c'e' un'orda notturna. Chi muore torna all'alba se almeno un compagno e' vivo; game over se muoiono tutti.
* Personaggio personalizzabile (capelli, colori, nome): salvato in `dead_pixels.cfg`.

## Bilanciamento
Tutti i numeri principali sono in `src/defs.hpp` (durata giorno, fame, rigenerazione e ricette di sopravvivenza).


### Controlli aggiornati
- **TAB**: alterna mouse bloccato (camera controllabile, nessun puntatore) e mouse libero (puntatore visibile per l'interfaccia, camera ferma).
- **DX con il Fucile**: mira. Il mirino al centro appare solo mentre miri col Fucile oppure con il mouse libero (TAB).
- **E**: entra/esci dalle case e interagisci. A schermo compare sempre il prompt di cio' che fara' E (es. "[E] Apri la cassa"). Le casse di provviste sono cubi 3D con banda gialla e croce rossa, marcatore giallo sopra quando sei vicino e punto giallo sulla minimappa; si aprono da piu' lontano e hanno priorita' sulla porta vicina.
- **R**: ripara la porta vicina consumando 2 tronchi di legno; ogni riparazione recupera 35 punti, fino a 100.
- Le porte hanno 100 punti di durabilita' e possono essere danneggiate dagli zombie.
- Player e zombie usano gli sprite pixel-art 16-bit originali come billboard nel mondo 3D.
- L'ascia resta disponibile; il nuovo Fucile e' un oggetto arcade distinto ottenibile come bottino.

### Camera e sprite
- Gli sprite di giocatori e zombie restano verticali anche quando guardi in alto o in basso.
- Le direzioni dello sprite sono selezionate rispetto alla camera, così il fronte/profilo/retro restano coerenti mentre ruoti.
- Alberi, personaggi e oggetti trasparenti sono ordinati dal più lontano al più vicino nello spazio della camera, non sugli assi della mappa.
- La telecamera si accorcia prima di attraversare pareti e case; il piano vicino è impostato per non tagliare il personaggio.

### Correzioni camera, puntatore, casse e case
- **Vibrazione della visuale**: la distanza anti-muro della camera ora e' interpolata (rientra in fretta, si riallunga piano) invece di saltare quando il raggio sfiorava un angolo/cassa/roccia; anche passaggio interno/esterno, FOV e inseguimento del giocatore sono graduali e indipendenti dal frame-rate, gli spike del mouse sono tagliati e non c'e' piu' il doppio limite VSYNC + 60 FPS che alternava frame da 16/33 ms.
- **Puntatore**: rimosso il mirino fisso al centro (ce n'erano due sovrapposti). Compare solo mirando col Fucile (DX tenuto premuto) oppure con mouse libero (TAB/menu).
- **Casse**: cubo 3D riconoscibile (banda gialla, croce rossa), marcatore e minimappa, prompt [E], raggio di interazione piu' ampio (1.9), priorita' sulla porta e cespugli vuoti che non le bloccano piu'; spawn davanti alla casa invece che incollato al muro laterale.
- **Case**: piu' grandi (5-7 x 4-5) e tutte diverse in modo deterministico dalla posizione (6 colori di muro, 6 di tetto, porta/persiane/portico/camino, altezza, finestre, interni con tappeto e arredi in disposizioni diverse; uguali per host e client senza dati extra in rete). Dentro casa il personaggio e' piu' piccolo e la camera non viene piu' schiacciata contro il muro, cosi' si vede tutta la stanza.

### Aggiornamento: mouse, fullscreen, menu, auto, inventario e casse
- **Mouse che usciva dalla finestra**: era un bug introdotto con la correzione precedente. In GLFW i modi cursore NORMAL/HIDDEN/DISABLED si escludono: chiamare `HideCursor()` mentre il cursore era catturato per il mouse-look annullava la cattura. Ora c'e' un unico gestore con tre modalita' (catturato / libero nascosto / sistema), con ricattura automatica quando la finestra riprende il focus.
- **Schermo intero e Impostazioni**: nuova sezione Impostazioni dal menu principale e dalla pausa (schermo intero, sensibilita' mouse, inverti asse Y, distanza camera, suggerimenti a schermo, VSync), salvata in `dead_pixels.cfg`. **F11** alterna lo schermo intero in qualsiasi momento.
- **Menu ridisegnati**: pannelli arrotondati con ombra, pulsanti con hover animato, titolo pulsante; restyle di personaggio, unisciti, lobby, pausa e game over.
- **HUD pulita**: rimosse le scritte permanenti in alto e in basso e i messaggi di entrata/uscita casa; restano barre, giorno/ora, minimappa, inventario, chat e prompt [E]. Le scritte di aiuto si possono riattivare dalle Impostazioni.
- **Oggetto in mano visibile**: l'oggetto selezionato (ascia compresa) si vede accanto al personaggio, oscilla camminando e ruota durante l'attacco; vale anche per i compagni in co-op.
- **Auto**: 16 auto colorate sparse casualmente sulla mappa (vicino ai villaggi e ai sentieri, puntini azzurri sulla minimappa). Sono chiuse: servono le **Chiavi auto**, che si trovano casualmente nelle casse (garantite entro poche casse). Una chiave sblocca un'auto per sempre. Guida con W/S, sterzo A/D, SHIFT turbo, SPAZIO freno, E scendi; ad alta velocita' puoi investire gli zombie e in auto subisci meno danni. Sincronizzate in co-op (host autoritativo).
- **Inventario gestibile**: TAB o I apre il pannello inventario: trascina gli oggetti per riordinarli, click destro lascia 1, pulsanti "Lascia 1" / "Lascia tutto". Q lascia tutto lo stack, SHIFT+Q lascia 1.
- **Menu casse**: E su una cassa apre un menu con il contenuto (3-5 oggetti): prendi singoli oggetti o tutto; cio' che lasci resta nella cassa per dopo, e la cassa sparisce solo quando e' vuota.
- Nota protocollo: auto, chiavi e menu casse cambiano il protocollo di rete: host e client devono usare la stessa versione.

### Correzioni: fullscreen, tastiera, flicker oggetto in mano
- **Schermo intero vero**: ora usa la modalita' borderless alla risoluzione nativa del monitor (`ToggleBorderlessWindowed`). Prima `ToggleFullscreen()` cambiava modalita' video alla risoluzione della finestra e il risultato era una finestra ingrandita con barra del titolo e taskbar visibili. Uscendo dallo schermo intero la finestra torna a 1440x810 centrata.
- **Inserimento da tastiera**: la coda dei caratteri veniva svuotata dopo `EndDrawing()`, cioe' subito dopo che raylib l'aveva riempita con `PollInputEvents()`; nomi, codice stanza, IP e chat/comandi non ricevevano mai le lettere. Ora la coda si svuota solo a inizio frame e solo quando nessun campo di testo e' attivo.
- **Flicker oggetto in mano**: l'oggetto e il personaggio erano billboard sullo stesso piano e si contendevano la profondita' (z-fighting). L'oggetto e' ora spostato verso la camera e non scrive nel depth buffer.

### Resistenza auto e oggetto in mano
- **Barra della resistenza auto**: ogni auto ha 100 punti resistenza, mostrati con barra e numero sopra l'auto quando sei vicino o la stai guidando (verde/giallo/rosso). Gli urti danneggiano in proporzione alla velocita' d'impatto (a tutta velocita' contro un muro circa -30), strisciare contro gli ostacoli e investire zombie logorano poco alla volta. La carrozzeria si scurisce con i danni e sotto 40 punti esce fumo dal cofano. A 0 l'auto e' distrutta e non parte piu': si ripara con **R** vicino all'auto, 2 rottami per +35 punti (il prompt [E] lo segnala quando hai i rottami). Resistenza sincronizzata in co-op.
- **Oggetto in mano**: corretto il segno dello spostamento verso la camera (era finito dietro il personaggio e non si vedeva piu'); resta davanti al piano del personaggio, quindi visibile e senza flicker.

- **Stanze online con codice breve**: nuovo server relay (`deadpixels-relay`, `src/relay.cpp`). "Crea stanza" apre la
  stanza sul relay e mostra un codice di 6 caratteri; gli amici entrano da "Unisciti con codice" da qualsiasi rete,
  senza port forwarding ne' IP pubblico. Indirizzo del relay in Impostazioni > Server stanze (anche dominio,
  risoluzione DNS aggiunta). Modalita' LAN diretta storica disponibile lasciando vuoto il campo.
  Script pronto per una VM Ubuntu: `server/setup-relay.sh` (compila, installa come servizio systemd, apre la porta locale).

- **Il PC host fa da server, con UPnP automatico**: di default "Crea stanza" ospita la partita sul PC di chi
  la crea e chiede al router via UPnP di aprire la porta TCP 27015; se riesce il codice stanza contiene
  l'IP pubblico e vale su internet senza configurazioni manuali, altrimenti la lobby avvisa che il codice
  vale solo in LAN. Il relay con codice breve resta disponibile impostando Impostazioni > Server stanze.

## Relay online gratuito su Render (WebSocket)

Per stanze con codice breve senza tenere finestre aperte sul proprio PC:

1. Metti questa cartella in un repository GitHub.
2. Su [render.com](https://render.com) crea un account gratuito, poi
   **New -> Blueprint** e collega il repository: `render.yaml` configura
   da solo il servizio gratuito `deadpixels-relay` (server in
   `server/relay_ws.py`, solo Python standard, nessuna dipendenza).
3. A deploy finito Render mostra un indirizzo tipo
   `https://deadpixels-relay.onrender.com`.
4. Nel gioco, tu e i tuoi amici impostate in **Impostazioni -> Server stanze**:
   `wss://deadpixels-relay.onrender.com`
5. **Crea stanza** genera il codice di 6 caratteri; gli altri entrano da
   **Unisciti con codice**.

Note: il piano gratuito Render addormenta il servizio dopo ~15 minuti senza
traffico; la prima stanza puo' impiegare circa un minuto a partire mentre
si risveglia (il gioco aspetta fino a 90 secondi). Su Windows la connessione
`wss://` usa WinHTTP di sistema, nessuna libreria extra.
