/* midi.c — voir midi.h */
#define _GNU_SOURCE
#include "midi.h"
#include <pthread.h>
#include <time.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <unistd.h>
#include <errno.h>
#include <dirent.h>
#ifdef HAVE_ALSA
#include <alsa/asoundlib.h>
#include <poll.h>
#endif

#define QN 8192
#define MAXP 16
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;   /* file + horloges + listes */
static MidiMsg q[QN]; static unsigned qh, qt;
static ClockStat cs[2];
static MidiPort plist[MAXP]; static int np;
static RawCtr rawc[8]; static int nraw;
static volatile int running, demo, loopback, want_scan;
static volatile int clk_on; static volatile double clk_bpm = 120.0;
static pthread_t th_in, th_clk; static int th_in_ok, th_clk_ok;
static double t0 = -1;
static char status[96] = "FERME";

double midi_now(void) {
  struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
  double s = ts.tv_sec + ts.tv_nsec * 1e-9;
  if (t0 < 0) t0 = s;
  return s - t0;
}

/* ---- horloge entrante/sortante: calculée au moment de l'événement (précision max) ---- */
static void clk_tick(ClockStat *c, double t) {
  if (c->have && t - c->last_t > 2.0) { c->ivi = 0; c->bpm = 0; }       /* flux interrompu */
  if (c->have && t - c->last_t <= 2.0) {
    c->iv[c->ivi % CLK_HIST] = t - c->last_t; c->ivi++;
    int n = c->ivi < CLK_HIST ? c->ivi : CLK_HIST, m = n < 24 ? n : 24; double s = 0;
    for (int i = 0; i < m; i++) s += c->iv[(c->ivi - 1 - i) % CLK_HIST];
    c->bpm = 60.0 / (24.0 * (s / m));
    double sum = 0, sq = 0, mn = 1e9, mx = 0;
    for (int i = 0; i < n; i++) { double v = c->iv[i]; sum += v; sq += v * v; if (v < mn) mn = v; if (v > mx) mx = v; }
    double avg = sum / n, var = sq / n - avg * avg; if (var < 0) var = 0;
    c->avg_ms = avg * 1e3; c->min_ms = mn * 1e3; c->max_ms = mx * 1e3; c->jitter_pct = sqrt(var) / avg * 100.0;
  }
  c->last_t = t; c->have = 1; c->ticks++; if (c->running) c->pos++;
}

static void push(int dir, const uint8_t *b, int len, double t) {
  MidiMsg m; memset(&m, 0, sizeof m); m.t = t; m.dir = dir; m.len = len > 255 ? 255 : len;
  for (int i = 0; i < 3 && i < len; i++) m.b[i] = b[i];
  pthread_mutex_lock(&mu);
  ClockStat *c = &cs[dir];
  switch (b[0]) {
    case 0xF8: clk_tick(c, t); break;
    case 0xFA: c->running = 1; c->pos = 0; break;
    case 0xFB: c->running = 1; break;
    case 0xFC: c->running = 0; break;
    case 0xF2: c->pos = (uint64_t)(b[1] | (b[2] << 7)) * 6; break;
  }
  if (((qh + 1) % QN) != qt) { q[qh] = m; qh = (qh + 1) % QN; }
  pthread_mutex_unlock(&mu);
}

int midi_pop(MidiMsg *m) {
  int r = 0; pthread_mutex_lock(&mu);
  if (qt != qh) { *m = q[qt]; qt = (qt + 1) % QN; r = 1; }
  pthread_mutex_unlock(&mu); return r;
}
void midi_get_clock(int dir, ClockStat *o) { pthread_mutex_lock(&mu); *o = cs[dir]; pthread_mutex_unlock(&mu); }
void midi_reset_clock(int dir) { pthread_mutex_lock(&mu); memset(&cs[dir], 0, sizeof cs[dir]); pthread_mutex_unlock(&mu); }
int midi_ports(MidiPort *p, int max) { pthread_mutex_lock(&mu); int n = np < max ? np : max; memcpy(p, plist, n * sizeof *p); pthread_mutex_unlock(&mu); return n; }
int midi_raw(RawCtr *c, int max) { pthread_mutex_lock(&mu); int n = nraw < max ? nraw : max; memcpy(c, rawc, n * sizeof *c); pthread_mutex_unlock(&mu); return n; }
const char *midi_status(void) { return status; }
int midi_get_loopback(void) { return loopback; }
void midi_rescan(void) { want_scan = 1; }

/* ---- compteurs du noyau: /proc/asound/cardN/midiM (indépendants de notre code) ---- */
static void read_proc(void) {
  RawCtr tmp[8]; int n = 0;
  for (int card = 0; card < 8 && n < 8; card++) for (int dev = 0; dev < 4 && n < 8; dev++) {
    char path[64], line[128]; snprintf(path, sizeof path, "/proc/asound/card%d/midi%d", card, dev);
    FILE *f = fopen(path, "r"); if (!f) continue;
    RawCtr r; memset(&r, 0, sizeof r); r.card = card; int first = 1;
    while (fgets(line, sizeof line, f)) {
      if (first) { line[strcspn(line, "\n")] = 0; snprintf(r.name, sizeof r.name, "C%d %s", card, line); first = 0; continue; }
      long v; if (sscanf(line, " Rx bytes : %ld", &v) == 1) { r.rx = v; r.has_rx = 1; }
      if (sscanf(line, " Tx bytes : %ld", &v) == 1) { r.tx = v; r.has_tx = 1; }
    }
    fclose(f); tmp[n++] = r;
  }
  pthread_mutex_lock(&mu); memcpy(rawc, tmp, sizeof tmp); nraw = n; pthread_mutex_unlock(&mu);
}

/* ---- reset USB logiciel: authorized 0 puis 1 sur le peripherique du port MIDI (root requis) ---- */
static void write_str(const char *path, const char *v) { FILE *f = fopen(path, "w"); if (f) { fputs(v, f); fclose(f); } }
static int find_usb_dev(int card, char *name, int nsz) {          /* carte ALSA -> nom sysfs du peripherique USB (bus-port.port...) */
  int bus = 0, dev = 0; char p[160]; snprintf(p, sizeof p, "/proc/asound/card%d/usbbus", card); FILE *f = fopen(p, "r"); if (!f) return 0;
  if (fscanf(f, "%d/%d", &bus, &dev) != 2) { fclose(f); return 0; } fclose(f);
  DIR *d = opendir("/sys/bus/usb/devices"); if (!d) return 0; struct dirent *e; int found = 0;
  while ((e = readdir(d))) {
    if (e->d_name[0] == '.' || strchr(e->d_name, ':')) continue; int b = -1, n = -1;
    snprintf(p, sizeof p, "/sys/bus/usb/devices/%s/busnum", e->d_name); if ((f = fopen(p, "r"))) { if (fscanf(f, "%d", &b) != 1) b = -1; fclose(f); }
    snprintf(p, sizeof p, "/sys/bus/usb/devices/%s/devnum", e->d_name); if ((f = fopen(p, "r"))) { if (fscanf(f, "%d", &n) != 1) n = -1; fclose(f); }
    if (b == bus && n == dev) { snprintf(name, nsz, "%s", e->d_name); found = 1; break; }
  }
  closedir(d); return found;
}
int midi_usb_path(int card, char *name, int nsz, int *speed) {
  if (!find_usb_dev(card, name, nsz)) return 0;
  char p[160]; snprintf(p, sizeof p, "/sys/bus/usb/devices/%s/speed", name); FILE *f = fopen(p, "r"); int sp = 0; if (f) { if (fscanf(f, "%d", &sp) != 1) sp = 0; fclose(f); } if (speed) *speed = sp; return 1;
}
static void *usbreset_thread(void *arg) {
  int card = (int)(long)arg, bus = 0, dev = 0; char p[160];
  snprintf(p, sizeof p, "/proc/asound/card%d/usbbus", card); FILE *f = fopen(p, "r"); if (!f) return NULL;
  if (fscanf(f, "%d/%d", &bus, &dev) != 2) { fclose(f); return NULL; } fclose(f);
  DIR *d = opendir("/sys/bus/usb/devices"); if (!d) return NULL; struct dirent *e; char target[160] = "";
  while ((e = readdir(d))) {
    if (e->d_name[0] == '.' || strchr(e->d_name, ':')) continue; int b = -1, n = -1;
    snprintf(p, sizeof p, "/sys/bus/usb/devices/%s/busnum", e->d_name); if ((f = fopen(p, "r"))) { if (fscanf(f, "%d", &b) != 1) b = -1; fclose(f); }
    snprintf(p, sizeof p, "/sys/bus/usb/devices/%s/devnum", e->d_name); if ((f = fopen(p, "r"))) { if (fscanf(f, "%d", &n) != 1) n = -1; fclose(f); }
    if (b == bus && n == dev) { snprintf(target, sizeof target, "/sys/bus/usb/devices/%s/authorized", e->d_name); break; }
  }
  closedir(d); if (!target[0]) return NULL;
  write_str(target, "0"); usleep(1500000); write_str(target, "1"); want_scan = 1; return NULL;
}
int midi_usb_reset(void) {
  RawCtr c[8]; int n = midi_raw(c, 8), k = 0;
  for (int i = 0; i < n; i++) { pthread_t t; if (pthread_create(&t, NULL, usbreset_thread, (void *)(long)c[i].card) == 0) { pthread_detach(t); k++; } }
  return k;
}

/* ---- sortie: livraison dépend du moteur ---- */
#ifdef HAVE_ALSA
static snd_seq_t *seq; static int my_in, my_out, my_client;
static snd_midi_event_t *dec, *enc;
static pthread_mutex_t smu = PTHREAD_MUTEX_INITIALIZER;   /* sortie + scan */
static void deliver(const uint8_t *b, int len) {
  if (demo || !seq) return;
  pthread_mutex_lock(&smu);
  snd_seq_event_t ev; snd_seq_ev_clear(&ev); snd_midi_event_reset_encode(enc);
  long r = snd_midi_event_encode(enc, b, len, &ev);
  if (r > 0 && ev.type != SND_SEQ_EVENT_NONE) {
    snd_seq_ev_set_source(&ev, my_out); snd_seq_ev_set_subs(&ev); snd_seq_ev_set_direct(&ev);
    snd_seq_event_output_direct(seq, &ev);
  }
  pthread_mutex_unlock(&smu);
}
static void scan(void) {
  snd_seq_client_info_t *ci; snd_seq_port_info_t *pi;
  snd_seq_client_info_alloca(&ci); snd_seq_port_info_alloca(&pi);
  MidiPort nl[MAXP]; int n = 0;
  pthread_mutex_lock(&smu);
  snd_seq_client_info_set_client(ci, -1);
  while (snd_seq_query_next_client(seq, ci) >= 0 && n < MAXP) {
    int cl = snd_seq_client_info_get_client(ci);
    if (cl == 0 || cl == my_client || (cl == 14 && !loopback)) continue;
    snd_seq_port_info_set_client(pi, cl); snd_seq_port_info_set_port(pi, -1);
    while (snd_seq_query_next_port(seq, pi) >= 0 && n < MAXP) {
      unsigned caps = snd_seq_port_info_get_capability(pi);
      if (caps & SND_SEQ_PORT_CAP_NO_EXPORT) continue;
      int canR = (caps & SND_SEQ_PORT_CAP_READ) && (caps & SND_SEQ_PORT_CAP_SUBS_READ);
      int canW = (caps & SND_SEQ_PORT_CAP_WRITE) && (caps & SND_SEQ_PORT_CAP_SUBS_WRITE);
      if (!canR && !canW) continue;
      int po = snd_seq_port_info_get_port(pi);
      MidiPort e; memset(&e, 0, sizeof e); e.cl = cl; e.po = po; e.card = snd_seq_client_info_get_card(ci); snprintf(e.client, sizeof e.client, "%s", snd_seq_client_info_get_name(ci));
      /* on (re)tente a chaque passage: -EBUSY = deja relie. Un appareil rebranche garde parfois le meme numero. */
      if (canR) { int r = snd_seq_connect_from(seq, my_in, cl, po);  e.in  = (r >= 0 || r == -EBUSY); }   /* lire cet appareil */
      if (canW) { int r = snd_seq_connect_to(seq, my_out, cl, po);   e.out = (r >= 0 || r == -EBUSY); }   /* ecrire vers lui */
      snprintf(e.name, sizeof e.name, "%s", snd_seq_port_info_get_name(pi));
      nl[n++] = e;
    }
  }
  pthread_mutex_unlock(&smu);
  pthread_mutex_lock(&mu); memcpy(plist, nl, n * sizeof *nl); np = n; pthread_mutex_unlock(&mu);
}
void midi_set_loopback(int on) {
  loopback = on;
  if (!on && seq) {                                       /* couper les liens vers Midi Through */
    pthread_mutex_lock(&smu);
    for (int i = 0; i < np; i++) if (plist[i].cl == 14) {
      snd_seq_disconnect_from(seq, my_in, 14, plist[i].po); snd_seq_disconnect_to(seq, my_out, 14, plist[i].po); }
    pthread_mutex_unlock(&smu);
  }
  want_scan = 1;
}
static void *in_thread(void *arg) {
  struct pollfd pfd[4]; int npfd = snd_seq_poll_descriptors(seq, pfd, 4, POLLIN); double last = -9;
  while (running) {
    poll(pfd, npfd, 250);
    snd_seq_event_t *ev;
    while (snd_seq_event_input(seq, &ev) >= 0 && ev) {
      double t = midi_now(); uint8_t buf[16];
      if (ev->source.client == SND_SEQ_CLIENT_SYSTEM) { want_scan = 1; continue; }   /* annonce: port ajoute/retire -> reconnexion immediate */
      if (ev->type == SND_SEQ_EVENT_SYSEX) { uint8_t s = 0xF0; push(MIDI_IN, &s, ev->data.ext.len, t); continue; }
      snd_midi_event_reset_decode(dec);
      int n = snd_midi_event_decode(dec, buf, sizeof buf, ev);        /* événement ALSA -> octets MIDI bruts */
      if (n > 0) push(MIDI_IN, buf, n, t);
    }
    double t = midi_now();
    if (want_scan || t - last > 0.5) { want_scan = 0; last = t; scan(); read_proc(); }
  }
  return NULL;
}
static int alsa_open(void) {
  if (snd_seq_open(&seq, "hw", SND_SEQ_OPEN_DUPLEX, 0) < 0) { seq = NULL; return -1; }
  snd_seq_nonblock(seq, 1);
  snd_seq_set_client_name(seq, "MIDI MONITOR");
  my_client = snd_seq_client_id(seq);
  my_in  = snd_seq_create_simple_port(seq, "in",  SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE, SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
  my_out = snd_seq_create_simple_port(seq, "out", SND_SEQ_PORT_CAP_READ  | SND_SEQ_PORT_CAP_SUBS_READ,  SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
  snd_seq_connect_from(seq, my_in, SND_SEQ_CLIENT_SYSTEM, SND_SEQ_PORT_SYSTEM_ANNOUNCE);   /* hotplug instantane */
  snd_midi_event_new(256, &dec); snd_midi_event_new(256, &enc);
  snd_midi_event_no_status(dec, 1); snd_midi_event_no_status(enc, 1);
  snprintf(status, sizeof status, "ALSA SEQ CLIENT %d", my_client);
  return pthread_create(&th_in, NULL, in_thread, NULL) == 0 ? (th_in_ok = 1, 0) : -1;
}
#else
static void deliver(const uint8_t *b, int len) { (void)b; (void)len; }
void midi_set_loopback(int on) { loopback = on; }
#endif

/* ---- horloge MIDI en sortie (thread, temps absolu). Une app musicale réelle
 *      devrait plutôt programmer ses événements dans une file ALSA (queue). ---- */
void midi_send(const uint8_t *b, int len) { double t = midi_now(); deliver(b, len); push(MIDI_OUT, b, len, t); }
void midi_clock_out(int on, double bpm) { if (bpm < 20) bpm = 20; if (bpm > 300) bpm = 300; clk_bpm = bpm; clk_on = on; }
static void *clk_thread(void *arg) {
  double next = 0; int was = 0; static const uint8_t F8 = 0xF8;
  while (running) {
    if (!clk_on) { was = 0; usleep(4000); continue; }
    double now = midi_now();
    if (!was) { next = now; was = 1; }
    if (now >= next) { midi_send(&F8, 1); next += 60.0 / (clk_bpm * 24.0); if (now - next > 0.1) next = now; }
    else { double w = next - now; if (w > 0.02) w = 0.02; usleep((useconds_t)(w * 1e6)); }
  }
  return NULL;
}

/* ---- mode démo: simule un appareil qui joue (horloge 124 BPM, notes, CC) ---- */
static void *demo_thread(void *arg) {
  double next = midi_now(), bpm = 124.0; long tick = 0; uint8_t m[3];
  m[0] = 0xFA; push(MIDI_IN, m, 1, midi_now());
  while (running) {
    double now = midi_now();
    if (now < next) { usleep(1500); continue; }
    double jit = ((rand() % 1000) - 500) * 1e-6;                  /* ±0,5 ms de gigue simulée */
    push(MIDI_IN, (m[0] = 0xF8, m), 1, now + jit);
    if (tick % 6 == 0) {                                          /* un pas de double-croche */
      static const int sc[8] = {0, 3, 5, 7, 10, 12, 7, 5}; int step = (tick / 6) % 16, n = 48 + sc[step % 8] + (step >= 8 ? 12 : 0);
      if (step % 2 == 0) { m[0] = 0x92; m[1] = 60 + sc[(step / 2) % 8]; m[2] = 90; push(MIDI_IN, m, 3, now); m[0] = 0x82; m[1] = 60 + sc[((step / 2) + 7) % 8]; m[2] = 0; push(MIDI_IN, m, 3, now); }
      if (step % 4 == 1) { m[0] = 0xB2; m[1] = 10; m[2] = (uint8_t)(64 + 60 * sin(tick / 40.0)); push(MIDI_IN, m, 3, now); m[1] = 91; m[2] = (uint8_t)((tick / 6) % 128); push(MIDI_IN, m, 3, now); m[0] = 0xB3; m[1] = 7; m[2] = (uint8_t)(100 + 20 * sin(tick / 25.0)); push(MIDI_IN, m, 3, now); }
      if (step % 4 != 3) { m[0] = 0x90; m[1] = n; m[2] = 60 + (step * 7) % 60; push(MIDI_IN, m, 3, now); }
      m[0] = 0x80; m[1] = 48 + sc[(step + 15) % 8] + ((step + 15) % 16 >= 8 ? 12 : 0); m[2] = 0; push(MIDI_IN, m, 3, now);
      { m[0] = 0xB0; m[1] = 71; m[2] = (uint8_t)(step < 8 ? step * 16 : (16 - step) * 16 - 1); push(MIDI_IN, m, 3, now); }
      if (step % 4 == 0) { m[0] = 0xB0; m[1] = 74; m[2] = (uint8_t)(63 + 63 * sin(tick / 90.0)); push(MIDI_IN, m, 3, now); }
      if (step == 1 || step == 9) { m[0] = 0x99; m[1] = 36; m[2] = 0; push(MIDI_IN, m, 3, now); }
      if (step == 0 || step == 8) { m[0] = 0x99; m[1] = 36; m[2] = 120; push(MIDI_IN, m, 3, now);
                                    m[0] = 0xB1; m[1] = 1; m[2] = (uint8_t)(tick / 6 % 128); push(MIDI_IN, m, 3, now); }
    }
    tick++; next += 60.0 / (bpm * 24.0);
    if (tick % (24 * 4 * 16) == 0) { m[0] = 0xFC; push(MIDI_IN, m, 1, now); m[0] = 0xFA; push(MIDI_IN, m, 1, now); tick = 0; }
  }
  return NULL;
}

int midi_open(int force_demo) {
  midi_now(); running = 1; demo = force_demo;
  int r = 0;
#ifdef HAVE_ALSA
  if (!demo) { if (alsa_open() < 0) { demo = 1; r = -1; snprintf(status, sizeof status, "ALSA INDISPONIBLE - DEMO"); } }
#else
  demo = 1;
#endif
  if (demo) {
    if (r == 0) snprintf(status, sizeof status, "DEMO (SANS ALSA)");
    plist[0] = (MidiPort){.cl = 20, .po = 0, .card = -1, .in = 1, .out = 1}; snprintf(plist[0].client, sizeof plist[0].client, "DEMO"); snprintf(plist[0].name, sizeof plist[0].name, "DEMO MIDI 1"); np = 1;
    if (pthread_create(&th_in, NULL, demo_thread, NULL) == 0) th_in_ok = 1;
  }
  if (pthread_create(&th_clk, NULL, clk_thread, NULL) == 0) th_clk_ok = 1;
  return demo ? 1 : 0;
}
void midi_close(void) {
  running = 0;
  if (th_in_ok) pthread_join(th_in, NULL);
  if (th_clk_ok) pthread_join(th_clk, NULL);
#ifdef HAVE_ALSA
  if (seq) { snd_seq_close(seq); seq = NULL; }
#endif
}
