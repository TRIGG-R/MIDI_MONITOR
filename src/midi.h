/* midi.h — module MIDI de référence pour le RG 40XX V (ROCKNIX).
 *
 * Une seule API pour toutes les apps :  midi_open / midi_pop / midi_send / horloge.
 * Sous Linux elle parle à ALSA *séquenceur* (pas rawmidi): plusieurs programmes
 * peuvent donc lire le même appareil en même temps (fini les « PORT BUSY »).
 * Sans ALSA (macOS, bureau) un mode démo simule un appareil.
 */
#ifndef MIDI_H
#define MIDI_H
#include <stdint.h>

#define MIDI_IN  0
#define MIDI_OUT 1
#define CLK_HIST 96

typedef struct { double t; uint8_t dir; uint8_t len; uint8_t b[3]; } MidiMsg;  /* b = 3 premiers octets */

typedef struct {            /* statistiques d'horloge (24 ppqn) pour un sens */
  int have, running; double last_t;
  double bpm, avg_ms, min_ms, max_ms, jitter_pct;
  uint64_t ticks, pos;      /* pos = ticks depuis START (ou SONGPOS) */
  double iv[CLK_HIST]; int ivi;   /* derniers intervalles en secondes (anneau) */
} ClockStat;

typedef struct { int cl, po, card; char name[48], client[32]; int in, out; } MidiPort;   /* card = carte ALSA (-1 si aucune) */       /* ports ALSA vus */
typedef struct { char name[24]; long rx, tx; int has_rx, has_tx, card; } RawCtr; /* compteurs noyau */

double midi_now(void);                       /* secondes depuis le démarrage (monotone) */
int    midi_open(int force_demo);            /* 0 = ALSA, 1 = démo, <0 = erreur */
void   midi_close(void);
const char *midi_status(void);
int    midi_pop(MidiMsg *m);                 /* 1 si un message (IN ou OUT) est disponible */
void   midi_send(const uint8_t *b, int len); /* envoie à tous les ports de sortie + journalise */
void   midi_clock_out(int on, double bpm);   /* génère l'horloge MIDI en sortie */
void   midi_get_clock(int dir, ClockStat *out);
void   midi_reset_clock(int dir);
int    midi_ports(MidiPort *p, int max);
int    midi_raw(RawCtr *c, int max);
void   midi_set_loopback(int on);            /* relie OUT -> IN via « Midi Through » (auto-test) */
int    midi_get_loopback(void);
void   midi_rescan(void);
int    midi_usb_path(int card, char *name, int nsz, int *speed_mbit);   /* ex. "2-1.2.1", 480/12 ; 0 si introuvable */
int    midi_usb_reset(void);                 /* re-enumere les appareils USB MIDI (comme un debranchement/rebranchement); retourne le nombre */
#endif
