# MIDI MONITOR — application de référence MIDI (RG 40XX V)

Moniteur MIDI **IN + OUT** : notes, CC, horloge (24 ppqn), START / CONTINUE / STOP, song position, pitch bend, program, sysex.
Écoute **constante** : tous les appareils sont reliés automatiquement (branchement à chaud), rien à lancer.

## Utilisation (640×480, un stick)
Pages (L1 / R1) : **LOG · CC · NOTES · CLOCK · SEND · PORTS**.

| Touche | Action |
|---|---|
| L1 / R1 | page précédente / suivante |
| Select | vue IN / OUT / IN+OUT (LOG, CC, NOTES) |
| Start (seul) | aucune fonction (rien n est caché ni mis en pause) |
| **Select + Start** | **quitter** |
| **X** | **effacer** sur toutes les pages (LOG, CC, NOTES, CLOCK, PORTS) ; sur SEND : Select+X (X seul = START) |

- **LOG** : tous les messages horodatés. Y = afficher/cacher l'horloge, haut/bas = défiler.
  Un cadre rouge « AUCUN SIGNAL MIDI EN ENTRÉE » apparaît après 3 s sans trafic, avec le compteur du noyau.
- **CC** : une piste par (canal, CC) reçu, détectée en continu (128 max), triée par canal puis CC, couleur = canal.
  Courbe en escalier dans le temps. Gauche/droite = fenêtre (4/8/16/32 s), haut/bas = défiler, Y = grille des 128 CC par canal.
- **NOTES** : piano roll défilant. Couleur = canal MIDI, légende des canaux en haut, nom de la note dans la barre,
  clarté = vélocité, clavier à gauche allumé pour les notes tenues. En vue IN+OUT les notes OUT ont un cadre orange.
- **CLOCK** : BPM, ▶ play / ■ stop, cadran (un tour = 1 noire = 24 ticks), mesure.temps.double-croche, régularité des 96 derniers ticks, gigue.
- **SEND** : A note (tenir), B CC, X START, Y STOP, R2 CONTINUE, L2 all notes off ; canal, note, vélocité, CC, horloge OUT + BPM, stick → CC.
- **PORTS** : moteur, ports ALSA reliés, compteurs RX/TX **du noyau** (/proc/asound), boucle OUT→IN (A, auto-test sans matériel).
- En-tête : icône **batterie** (% + CHARGE / BATT / PLEINE, lue dans /sys/class/power_supply) ; PORTS : bloc ALIMENTATION (tension, courant, charge, présence d'une alimentation USB externe, tension fournie au port). « ECOUTE N PORT » (vert) ou « AUCUN PORT MIDI » (rouge), BPM, RUN/STOP, activité IN/OUT.

## Pour les autres apps : copier `src/midi.c` + `src/midi.h`
- `midi_open(0)` : client ALSA **séquenceur** « MIDI MONITOR ». Reconnexion automatique (annonces ALSA + rescan toutes les 0,5 s ;
  on retente chaque connexion, -EBUSY = déjà reliée, donc un appareil rebranché avec le même numéro est retrouvé).
  Plusieurs apps peuvent lire le même appareil ; **ne jamais ouvrir `/dev/snd/midi*` directement** (un seul lecteur → « PORT BUSY »).
- `midi_pop(&m)` : file de messages IN **et** OUT (octets MIDI bruts, horodatés, secondes monotones).
- `midi_send(bytes, len)` : envoie à tous les ports de sortie (et journalise en OUT).
- `midi_get_clock(dir, &st)` : BPM, gigue, position, RUN/STOP, historique des intervalles.
- `midi_clock_out(on, bpm)` : maître d'horloge (thread). Pour une app musicale précise, programmer plutôt dans une file ALSA (queue).
- `midi_raw()` : compteurs RX/TX du noyau — dit si les octets arrivent *avant* tout programme.
- `-DHAVE_ALSA` + `-lasound` sur la machine ; sans cela (macOS) un mode démo simule un appareil (`--demo`).

## Build et déploiement
- Bureau (démo, captures) : `make shots` → `shots/*.png` (6 pages).
- Machine : `make arm64` (Docker, flux tar) → `build-arm64/midimon`.
- Déploiement : `/storage/roms/ports/midimon/midimon` + lanceur `/storage/roms/ports/MIDI-MONITOR.sh` (copié ici : `MIDI-MONITOR.sh`).
  Après l'ajout d'un lanceur : `systemctl restart essway` pour que le menu le voie.
- Reset USB sans écran : `./midimon --usbreset` (écrit `authorized` 0 puis 1 sur le périphérique USB du port MIDI ; root requis).
- Auto-test sans écran sur la console : `./midimon --selftest` (OUT → Midi Through → IN, vérifie messages et horloge).

## Outils de diagnostic (`tools/`)
- `coremidi_probe.c` (Mac) : liste les ports CoreMIDI et compte les ticks reçus par port.
- `usbraw.c` (console) : lit l'endpoint USB du mio sans le pilote audio (usbfs) — prouve si l'appareil envoie quelque chose.
- Sur la console : `cat /proc/asound/card*/midi0` (Rx/Tx du noyau), `aconnect -l`, `cat /sys/kernel/debug/usb/usbmon/2u` (trafic USB brut).

## Constats matériels (déc. 2026)
- ROCKNIX 20261101, noyau 7.2.0, `snd-usb-audio` intégré (pas de pilote à mettre à jour).
- **Digitakt en USB direct : fonctionne.** **mio (DIN) : a d'abord envoyé 0 octet** (confirmé au niveau USB brut, sans pilote),
  alors qu'il marchait sur le Mac avec le même dock ; il a fini par fonctionner après un rebranchement (cause non identifiée :
  alimentation du dock testée sans effet). Si cela se reproduit : page PORTS, regarder RX.
- Le mio est alimenté par l'USB ; il n'expose qu'un seul port (un câble) sous Linux comme sous macOS.

## Enquête mio (1er déc. 2026) — résumé
- Mac : mio + Digitakt DIN OK à chaque essai (240 ticks / 6 s). Console : le mio accuse tout ce qu'on lui envoie mais n'envoie **jamais** rien (compteur noyau RX = 0, lecture USB brute = 0 octet).
- Écarté : version ROCKNIX/noyau (le plus récent), hub ou dock (même résultat sans hub, directement sur le contrôleur OHCI), alimentation (VBUS 5,0 V, hubs autoalimentés, aucune surintensité, dock alimenté sans effet), ordre de branchement, Digitakt en USB en parallèle, reset USB logiciel, SET_INTERFACE + CLEAR_HALT + paquets MIDI sortants (`tools/usbraw2.c`).
- Une seule fois le mio a envoyé du MIDI à la console (7 947 octets, état non reproductible).
- Pistes restantes : firmware / routage du mio via « mio Console » (Mac), autre boîtier USB-MIDI classique, ou Digitakt en USB (fonctionne toujours).
- iConfig 4.2.7 (Mac, installé dans /Applications, x86_64 sous Rosetta) : voit le mio (midi-01, matériel 1.0, firmware 1.0.7) mais n'offre que « Device Info » : aucun routage ni mode. Firmware 1.0.8 (2018) : notes sans rapport avec Linux, non flashé.

## RÈGLE CONFIRMÉE (1er déc. 2026) — alimenter le hub AVANT de brancher
**Le hub doit être alimenté (câble secteur) au moment où on le branche à la console et où on branche le mio. Ordre : 1) alimenter le hub → 2) le brancher à la console → 3) brancher le mio.**
Une fois que le mio envoie, on peut retirer l'alimentation du hub : il continue (testé, RX continue de monter).
Tests (RX noyau du mio) : hub alimenté → marche (27 644 → 28 495 o ; test D : 9 439 → 10 595 o) ; hub NON alimenté au branchement → muet (RX 0), quel que soit le port
(`2-1.2.3`, `2-1.2.1`, `2-1.1` essayés : le port n'a pas d'importance). Marche avec 2 hubs différents.
Pourquoi : non établi (hypothèse : le mio démarre mal sur le 5 V fourni par la console au branchement ; le hub alimenté lui donne une alimentation stable).
La console ne se recharge pas via ce port (elle fournit 5,1 V au bus, mode hôte) ; l'en-tête et PORTS montrent batterie, charge et port USB (`2-1.x`).
Dans l'app : page PORTS → MUET (rouge) = recommencer dans cet ordre.

## Charge de la console et test de coupure du 5 V USB-C (1er déc. 2026)
- Mesures : aucune alimentation d'entrée détectée même avec le hub alimenté (AXP717 : VBUS non valide, `axp20x-usb` present=0) ; broche ID active (mode hôte) ; la console fournit 5,1 V au port (régulateurs `usb0-vbus` et `boost` activés). Pas de contrôleur USB-PD. La charge via le hub (adaptateur USB-A → USB-C) est impossible ; seule piste : adaptateur OTG avec port de charge séparé (non testé).
- Alerte batterie faible dans l'app : ≤ 25 % (alterne avec les aides du bas ; fixe ≤ 10 %), icône d'en-tête qui clignote.
- **Test de coupure du 5 V** : `unbind` d'ehci/ohci ne coupe PAS le 5 V (régulateurs restent activés). `unbind` du pilote `musb-sunxi` provoque un **Oops noyau (NULL pointer)** : à NE PLUS FAIRE. Après `bind` d'ehci/ohci tout est revenu (hub, mio, Ethernet), mais le contrôleur musb reste retiré jusqu'au redémarrage (le mode périphérique OTG est indisponible ; le mode hôte fonctionne).
- Autre piège : le SSH passe par l'Ethernet du dock (USB) ; couper l'USB coupe aussi le SSH.
