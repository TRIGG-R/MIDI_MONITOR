/* MIDI MONITOR — RG 40XX V (640x480, un stick). MIDI IN et OUT: notes, CC, horloge, transport.
 * Interface en SDL2; tout le MIDI passe par midi.h (c'est le module à réutiliser dans les autres apps). */
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>
#include <ctype.h>
#include "midi.h"

#define SW 640
#define SH 480
typedef struct { uint8_t r, g, b; } Col;
static const Col BG = {11, 13, 16}, PANEL = {22, 26, 32}, LINE = {48, 55, 64}, WHITE = {226, 230, 235}, DIM = {112, 122, 134},
  GREEN = {86, 224, 150}, ORANGE = {255, 172, 72}, BLUE = {118, 164, 255}, PURPLE = {206, 150, 255}, YELLOW = {255, 222, 92},
  RED = {255, 92, 92}, CYAN = {96, 220, 230};

/* ---------- police 5x7 (ASCII 32..95; minuscules -> majuscules) ---------- */
static const uint8_t FONT[64][5] = {
{0,0,0,0,0},{0,0,0x5F,0,0},{0,7,0,7,0},{0x14,0x7F,0x14,0x7F,0x14},{0x24,0x2A,0x7F,0x2A,0x12},{0x23,0x13,8,0x64,0x62},{0x36,0x49,0x56,0x20,0x50},{0,8,7,3,0},
{0,0x1C,0x22,0x41,0},{0,0x41,0x22,0x1C,0},{0x2A,0x1C,0x7F,0x1C,0x2A},{8,8,0x3E,8,8},{0,0x80,0x70,0x30,0},{8,8,8,8,8},{0,0,0x60,0x60,0},{0x20,0x10,8,4,2},
{0x3E,0x51,0x49,0x45,0x3E},{0,0x42,0x7F,0x40,0},{0x72,0x49,0x49,0x49,0x46},{0x21,0x41,0x49,0x4D,0x33},{0x18,0x14,0x12,0x7F,0x10},{0x27,0x45,0x45,0x45,0x39},{0x3C,0x4A,0x49,0x49,0x31},{0x41,0x21,0x11,9,7},
{0x36,0x49,0x49,0x49,0x36},{0x46,0x49,0x49,0x29,0x1E},{0,0,0x14,0,0},{0,0x40,0x34,0,0},{0,8,0x14,0x22,0x41},{0x14,0x14,0x14,0x14,0x14},{0,0x41,0x22,0x14,8},{2,1,0x59,9,6},
{0x3E,0x41,0x5D,0x59,0x4E},{0x7C,0x12,0x11,0x12,0x7C},{0x7F,0x49,0x49,0x49,0x36},{0x3E,0x41,0x41,0x41,0x22},{0x7F,0x41,0x41,0x41,0x3E},{0x7F,0x49,0x49,0x49,0x41},{0x7F,9,9,9,1},{0x3E,0x41,0x41,0x51,0x73},
{0x7F,8,8,8,0x7F},{0,0x41,0x7F,0x41,0},{0x20,0x40,0x41,0x3F,1},{0x7F,8,0x14,0x22,0x41},{0x7F,0x40,0x40,0x40,0x40},{0x7F,2,0x1C,2,0x7F},{0x7F,4,8,0x10,0x7F},{0x3E,0x41,0x41,0x41,0x3E},
{0x7F,9,9,9,6},{0x3E,0x41,0x51,0x21,0x5E},{0x7F,9,0x19,0x29,0x46},{0x26,0x49,0x49,0x49,0x32},{3,1,0x7F,1,3},{0x3F,0x40,0x40,0x40,0x3F},{0x1F,0x20,0x40,0x20,0x1F},{0x3F,0x40,0x38,0x40,0x3F},
{0x63,0x14,8,0x14,0x63},{3,4,0x78,4,3},{0x61,0x59,0x49,0x4D,0x43},{0,0x7F,0x41,0x41,0x41},{2,4,8,0x10,0x20},{0,0x41,0x41,0x41,0x7F},{4,2,1,2,4},{0x40,0x40,0x40,0x40,0x40}};

static SDL_Renderer *ren; static SDL_Texture *fontTex;
static void font_init(void) {
  SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, 64 * 6, 8, 32, SDL_PIXELFORMAT_ARGB8888);
  SDL_FillRect(s, NULL, 0);
  for (int g = 0; g < 64; g++) for (int c = 0; c < 5; c++) for (int r = 0; r < 8; r++)
    if (FONT[g][c] >> r & 1) ((uint32_t *)((uint8_t *)s->pixels + r * s->pitch))[g * 6 + c] = 0xFFFFFFFF;
  fontTex = SDL_CreateTextureFromSurface(ren, s); SDL_FreeSurface(s);
  SDL_SetTextureBlendMode(fontTex, SDL_BLENDMODE_BLEND);
}
static void rect(int x, int y, int w, int h, Col c) { SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, 255); SDL_Rect r = {x, y, w, h}; SDL_RenderFillRect(ren, &r); }
static void outline(int x, int y, int w, int h, Col c) { SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, 255); SDL_Rect r = {x, y, w, h}; SDL_RenderDrawRect(ren, &r); }
static int txt(int x, int y, int sc, Col c, const char *fmt, ...) {
  char buf[160]; va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
  SDL_SetTextureColorMod(fontTex, c.r, c.g, c.b);
  for (const char *p = buf; *p; p++, x += 6 * sc) {
    int ch = toupper((unsigned char)*p); if (ch < 32 || ch > 95) ch = '?';
    SDL_Rect s = {(ch - 32) * 6, 0, 6, 8}, d = {x, y, 6 * sc, 8 * sc}; SDL_RenderCopy(ren, fontTex, &s, &d);
  }
  return x;
}

/* ---------- état ---------- */
enum { P_LOG, P_CC, P_NOTES, P_CLOCK, P_SEND, P_PORTS, NPAGES };
static const char *PNAME[NPAGES] = {"LOG", "CC", "NOTES", "CLOCK", "SEND", "PORTS"};
typedef struct { uint8_t dir, cls; double t; char s[56]; } Line;
enum { C_NOTE, C_CC, C_OTHER, C_CLK, C_TRANS, C_SYS };
#define NL 600
static Line lines[NL]; static int nlines, lhead;           /* anneau */
static long cnt[2][5];                                      /* note, cc, clock, transport, autre */
static int ccv[2][16][128]; static double cct[2][16][128];
static int notev[2][16][128]; static double notet[2][16][128];
static double lastact[2];
static int page, logview = 2, ccview, noteview, ccch, scroll_off, showclk, paused, quit;
static int snd_ch, snd_note = 60, snd_vel = 100, snd_ccn = 74, snd_ccv = 64, snd_clk, snd_stick;
static double snd_bpm = 120; static int snd_row, held_note = -1, held_ch;
static int last_sx = -1, last_sy = -1;
static double reset_t = -99; static int reset_n;
static double now_t, vt;                                   /* vt = temps d'affichage (fige en pause) */
static int winsel = 1, ccmode, lane_off; static const double WINS[4] = {4, 8, 16, 32};
typedef struct { double t0, t1; uint8_t dir, ch, n, vel; } NoteRec;       /* t1 < 0: note encore tenue */
#define NR 2048
static NoteRec nrec[NR]; static int nrn, nrh;
static void note_rec_off(int d, int ch, int n, double t) {
  for (int i = 0; i < nrn && i < 800; i++) { NoteRec *r = &nrec[(nrh - 1 - i + NR) % NR]; if (r->t1 < 0 && r->dir == d && r->ch == ch && r->n == n) { r->t1 = t; return; } }
}
static void note_rec_on(int d, int ch, int n, int v, double t) {
  note_rec_off(d, ch, n, t); NoteRec *r = &nrec[nrh]; r->t0 = t; r->t1 = -1; r->dir = d; r->ch = ch; r->n = n; r->vel = v; nrh = (nrh + 1) % NR; if (nrn < NR) nrn++;
}
#define TP 1024
typedef struct { uint8_t dir, ch, cc; int n, h; struct { float t; uint8_t v; } p[TP]; } Trace;
#define MAXTR 128
static Trace trc[MAXTR]; static int ntrc;
static void trace_add(int d, int ch, int cc, int v, double t) {
  int i; for (i = 0; i < ntrc; i++) if (trc[i].dir == d && trc[i].ch == ch && trc[i].cc == cc) break;
  if (i == ntrc) { if (ntrc == MAXTR) return; memset(&trc[ntrc], 0, sizeof(Trace)); trc[ntrc].dir = d; trc[ntrc].ch = ch; trc[ntrc].cc = cc; ntrc++; }
  Trace *x = &trc[i]; x->p[x->h].t = (float)t; x->p[x->h].v = v; x->h = (x->h + 1) % TP; if (x->n < TP) x->n++;
}
static Col chcol(int ch) {                       /* une couleur par canal MIDI (teintes bien espacees) */
  float h = fmodf(ch * 137.5f + 10.f, 360.f) / 60.f, sat = 0.62f, v = 1.f; int i = (int)h; float f = h - i, pp = v * (1 - sat), q = v * (1 - sat * f), t = v * (1 - sat * (1 - f)), r, g, b;
  switch (i % 6) { case 0: r = v; g = t; b = pp; break; case 1: r = q; g = v; b = pp; break; case 2: r = pp; g = v; b = t; break; case 3: r = pp; g = q; b = v; break; case 4: r = t; g = pp; b = v; break; default: r = v; g = pp; b = q; }
  return (Col){(uint8_t)(r * 255), (uint8_t)(g * 255), (uint8_t)(b * 255)};
}
static void line(int x0, int y0, int x1, int y1, Col c) { SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, 255); SDL_RenderDrawLine(ren, x0, y0, x1, y1); }
static void icon_play(int x, int y, int sz, Col c) { for (int i = 0; i < sz; i++) { int h = (int)(sz * (1.0 - (double)i / sz)); if (h < 1) h = 1; rect(x + i, y + (sz - h) / 2, 1, h, c); } }
static void icon_stop(int x, int y, int sz, Col c) { rect(x, y, sz, sz, c); }
static void dial(int cx, int cy, int r, const ClockStat *c, Col col) {        /* un tour = une noire = 24 ticks */
  for (int i = 0; i < 24; i++) {
    double a = i / 24.0 * 6.2831853 - 1.5707963; int r0 = i % 6 == 0 ? r - 10 : r - 5; Col k = i % 6 == 0 ? DIM : LINE;
    line(cx + (int)(cos(a) * r0), cy + (int)(sin(a) * r0), cx + (int)(cos(a) * r), cy + (int)(sin(a) * r), k);
  }
  int t = (int)(c->ticks % 24); double a = t / 24.0 * 6.2831853 - 1.5707963;
  line(cx, cy, cx + (int)(cos(a) * (r - 4)), cy + (int)(sin(a) * (r - 4)), col); rect(cx - 2, cy - 2, 5, 5, col);
  int beat = c->running ? (int)(c->pos / 24 % 4) : -1;
  for (int i = 0; i < 4; i++) rect(cx - 30 + i * 18, cy + r + 8, 12, 6, i == beat ? col : LINE);
}

static const char *NN[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static void note_name(int n, char *o) { sprintf(o, "%s%d", NN[n % 12], n / 12 - 1); }

static void add_line(int dir, int cls, double t, const char *s) {
  Line *l = &lines[(lhead + nlines) % NL]; if (nlines == NL) { lhead = (lhead + 1) % NL; } else nlines++;
  l->dir = dir; l->cls = cls; l->t = t; snprintf(l->s, sizeof l->s, "%s", s); if (scroll_off) scroll_off = scroll_off < NL ? scroll_off + 1 : scroll_off;
}

/* Décodage MIDI: octets -> texte + mise à jour des tables. Même fonction pour IN et OUT. */
static void apply(const MidiMsg *m) {
  int d = m->dir; uint8_t s = m->b[0], a = m->b[1], b = m->b[2]; char t[64], nm[8];
  lastact[d] = m->t;
  if (s < 0xF0) {
    int ch = s & 15, ty = s & 0xF0;
    switch (ty) {
      case 0x90: if (b) { cnt[d][0]++; notev[d][ch][a] = b; notet[d][ch][a] = m->t; note_rec_on(d, ch, a, b, m->t); note_name(a, nm); sprintf(t, "CH%02d NOTE ON  %-3s (%d) V%d", ch + 1, nm, a, b); add_line(d, C_NOTE, m->t, t); break; } /* vel 0 = note off */
      /* fall through */
      case 0x80: cnt[d][0]++; note_rec_off(d, ch, a, m->t); notev[d][ch][a] = 0; notet[d][ch][a] = m->t; note_name(a, nm); sprintf(t, "CH%02d NOTE OFF %-3s (%d)", ch + 1, nm, a); add_line(d, C_NOTE, m->t, t); break;
      case 0xB0: cnt[d][1]++; ccv[d][ch][a] = b; cct[d][ch][a] = m->t; trace_add(d, ch, a, b, m->t); sprintf(t, "CH%02d CC %03d = %d", ch + 1, a, b); add_line(d, C_CC, m->t, t); break;
      case 0xC0: cnt[d][4]++; sprintf(t, "CH%02d PROGRAM %d", ch + 1, a); add_line(d, C_OTHER, m->t, t); break;
      case 0xE0: cnt[d][4]++; sprintf(t, "CH%02d PITCHBEND %d", ch + 1, (a | b << 7) - 8192); add_line(d, C_OTHER, m->t, t); break;
      case 0xD0: cnt[d][4]++; sprintf(t, "CH%02d AFTERTOUCH %d", ch + 1, a); add_line(d, C_OTHER, m->t, t); break;
      case 0xA0: cnt[d][4]++; note_name(a, nm); sprintf(t, "CH%02d POLY AT %s %d", ch + 1, nm, b); add_line(d, C_OTHER, m->t, t); break;
    }
    return;
  }
  switch (s) {
    case 0xF8: cnt[d][2]++; if (showclk) add_line(d, C_CLK, m->t, "CLOCK"); break;
    case 0xFA: cnt[d][3]++; add_line(d, C_TRANS, m->t, "START"); break;
    case 0xFB: cnt[d][3]++; add_line(d, C_TRANS, m->t, "CONTINUE"); break;
    case 0xFC: cnt[d][3]++; add_line(d, C_TRANS, m->t, "STOP"); break;
    case 0xF2: cnt[d][3]++; sprintf(t, "SONG POSITION %d", a | b << 7); add_line(d, C_TRANS, m->t, t); break;
    case 0xFE: cnt[d][4]++; if (showclk) add_line(d, C_CLK, m->t, "ACTIVE SENSING"); break;
    case 0xF0: cnt[d][4]++; sprintf(t, "SYSEX %d BYTES", m->len); add_line(d, C_SYS, m->t, t); break;
    default: cnt[d][4]++; sprintf(t, "SYSTEM %02X", s); add_line(d, C_SYS, m->t, t);
  }
}
static void clear_all(void) {
  nlines = lhead = 0; memset(cnt, 0, sizeof cnt); memset(notev, 0, sizeof notev); memset(notet, 0, sizeof notet); memset(cct, 0, sizeof cct);
  memset(ccv, -1, sizeof ccv); nrn = nrh = ntrc = lane_off = 0; midi_reset_clock(0); midi_reset_clock(1); scroll_off = 0;
}

/* ---------- entrées ---------- */
enum { B_A = 1, B_B = 2, B_X = 4, B_Y = 8, B_L1 = 16, B_R1 = 32, B_SEL = 64, B_START = 128, B_MENU = 256, B_UP = 512, B_DOWN = 1024, B_LEFT = 2048, B_RIGHT = 4096, B_L2 = 8192, B_R2 = 16384 };
static uint32_t held, prev; static float sx, sy; static SDL_GameController *pad; static SDL_Joystick *joy;
static double rep_t[16];
static int pressed(uint32_t b) { return (held & b) && !(prev & b); }
static int released(uint32_t b) { return !(held & b) && (prev & b); }
static int repeat(uint32_t b) {            /* appui, puis répétition rapide */
  int i = __builtin_ctz(b);
  if (pressed(b)) { rep_t[i] = now_t + 0.35; return 1; }
  if ((held & b) && now_t >= rep_t[i]) { rep_t[i] = now_t + 0.07; return 1; }
  return 0;
}
static void open_pads(void) {
  for (int i = 0; i < SDL_NumJoysticks(); i++) { if (!pad && SDL_IsGameController(i)) pad = SDL_GameControllerOpen(i); else if (!pad && !joy) joy = SDL_JoystickOpen(i); }
}
static void poll_input(void) {
  prev = held; held = 0; const uint8_t *k = SDL_GetKeyboardState(NULL); float kx = 0, ky = 0;
#define K(sc, bit) if (k[SDL_SCANCODE_##sc]) held |= bit;
  K(Z, B_A) K(X, B_B) K(C, B_X) K(V, B_Y) K(Q, B_L1) K(E, B_R1) K(RSHIFT, B_SEL) K(RETURN, B_START) K(TAB, B_MENU)
  K(UP, B_UP) K(DOWN, B_DOWN) K(LEFT, B_LEFT) K(RIGHT, B_RIGHT) K(1, B_L2) K(3, B_R2)
  if (k[SDL_SCANCODE_A]) kx -= 1; if (k[SDL_SCANCODE_D]) kx += 1; if (k[SDL_SCANCODE_W]) ky -= 1; if (k[SDL_SCANCODE_S]) ky += 1;
  sx = kx; sy = ky;
  if (pad) {
    float ax = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX) / 32767.0f, ay = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY) / 32767.0f;
    if (hypotf(ax, ay) > 0.10f) { sx = ax; sy = ay; }
#define PB(btn, bit) if (SDL_GameControllerGetButton(pad, btn)) held |= bit;
    PB(SDL_CONTROLLER_BUTTON_A, B_A) PB(SDL_CONTROLLER_BUTTON_B, B_B) PB(SDL_CONTROLLER_BUTTON_X, B_X) PB(SDL_CONTROLLER_BUTTON_Y, B_Y)
    PB(SDL_CONTROLLER_BUTTON_LEFTSHOULDER, B_L1) PB(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, B_R1) PB(SDL_CONTROLLER_BUTTON_BACK, B_SEL)
    PB(SDL_CONTROLLER_BUTTON_START, B_START) PB(SDL_CONTROLLER_BUTTON_GUIDE, B_MENU) PB(SDL_CONTROLLER_BUTTON_DPAD_UP, B_UP)
    PB(SDL_CONTROLLER_BUTTON_DPAD_DOWN, B_DOWN) PB(SDL_CONTROLLER_BUTTON_DPAD_LEFT, B_LEFT) PB(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, B_RIGHT)
    if (SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 12000) held |= B_L2;
    if (SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 12000) held |= B_R2;
  } else if (joy) {
    float ax = SDL_JoystickGetAxis(joy, 0) / 32767.0f, ay = SDL_JoystickGetAxis(joy, 1) / 32767.0f; if (hypotf(ax, ay) > 0.10f) { sx = ax; sy = ay; }
    uint8_t hat = SDL_JoystickGetHat(joy, 0); if (hat & SDL_HAT_UP) held |= B_UP; if (hat & SDL_HAT_DOWN) held |= B_DOWN; if (hat & SDL_HAT_LEFT) held |= B_LEFT; if (hat & SDL_HAT_RIGHT) held |= B_RIGHT;
    static const uint32_t JB[9] = {B_A, B_B, B_X, B_Y, B_L1, B_R1, B_SEL, B_START, B_MENU};
    for (int i = 0; i < 9 && i < SDL_JoystickNumButtons(joy); i++) if (SDL_JoystickGetButton(joy, i)) held |= JB[i];
  }
}

/* ---------- alimentation (sysfs ROCKNIX / AXP717) ---------- */
typedef struct { int ok, cap, usb_online, usb_present, charging, full, host; double volt, amp, vbus; char status[16]; } Power;
static Power pw;
static long rd_long(const char *path, long dflt) { FILE *f = fopen(path, "r"); long v = dflt; if (f) { if (fscanf(f, "%ld", &v) != 1) v = dflt; fclose(f); } return v; }
static void update_power(void) {
  if (pw.ok && pw.volt == 3.82 && pw.amp == 414) return;   /* valeurs de demonstration (captures) */
  static double t; if (now_t - t < 1.0) return; t = now_t;
  FILE *f = fopen("/sys/class/power_supply/battery/status", "r"); if (!f) { pw.ok = 0; return; }
  memset(pw.status, 0, sizeof pw.status); if (fscanf(f, "%15s", pw.status) != 1) pw.status[0] = 0; fclose(f); pw.ok = 1;
  pw.cap = (int)rd_long("/sys/class/power_supply/battery/capacity", -1); pw.volt = rd_long("/sys/class/power_supply/battery/voltage_now", 0) / 1e6; pw.amp = rd_long("/sys/class/power_supply/battery/current_now", 0) / 1e3;
  pw.usb_online = (int)rd_long("/sys/class/power_supply/axp20x-usb/online", 0); pw.usb_present = (int)rd_long("/sys/class/power_supply/axp20x-usb/present", 0);
  pw.charging = !strcmp(pw.status, "Charging"); pw.full = !strcmp(pw.status, "Full");
  pw.host = 0; f = fopen("/sys/class/extcon/extcon0/state", "r"); if (f) { char l[64]; while (fgets(l, sizeof l, f)) if (strstr(l, "USB-HOST=1")) pw.host = 1; fclose(f); }
  pw.vbus = 0; for (int i = 0; i < 40; i++) { char np[96], nm[32] = ""; snprintf(np, sizeof np, "/sys/class/regulator/regulator.%d/name", i); FILE *g = fopen(np, "r"); if (!g) continue; if (fscanf(g, "%31s", nm) != 1) nm[0] = 0; fclose(g);
    if (!strcmp(nm, "usb0-vbus")) { snprintf(np, sizeof np, "/sys/class/regulator/regulator.%d/microvolts", i); pw.vbus = rd_long(np, 0) / 1e6; } }
}
/* ---------- pages ---------- */
static const Col *dircol(int d) { return d ? &ORANGE : &GREEN; }
static void led(int x, int y, int d) { double a = now_t - lastact[d]; Col c = a < 0.12 ? *dircol(d) : (Col){40, 46, 54}; rect(x, y, 14, 14, c); outline(x, y, 14, 14, LINE); }

static void header(void) {
  rect(0, 0, SW, 46, PANEL); rect(0, 46, SW, 1, LINE);
  txt(8, 5, 2, WHITE, "MIDI MONITOR"); if (paused) txt(160, 5, 2, YELLOW, "||");
  txt(250, 5, 2, DIM, "IN"); led(278, 6, 0); txt(310, 5, 2, DIM, "OUT"); led(352, 6, 1);
  ClockStat c; midi_get_clock(0, &c); int alive = c.have && now_t - c.last_t < 0.6;
  if (alive) txt(384, 5, 2, BLUE, "%5.1f", c.bpm); else txt(384, 5, 2, DIM, "  ---");
  txt(462, 5, 2, DIM, "BPM");
  if (alive) { if (c.running) icon_play(516, 6, 16, GREEN); else icon_stop(517, 7, 14, RED); txt(540, 5, 2, c.running ? GREEN : RED, c.running ? "RUN" : "STOP"); }
  else txt(516, 5, 2, DIM, "----");
  int x = 8; for (int i = 0; i < NPAGES; i++) { x = txt(x, 26, 2, i == page ? WHITE : DIM, "%s", PNAME[i]); if (i == page) rect(x - 12 * (int)strlen(PNAME[i]), 43, 12 * (int)strlen(PNAME[i]), 2, WHITE); x += 18; }
  if (pw.ok) {                                              /* batterie + charge */
    Col bc = pw.cap > 25 ? GREEN : pw.cap > 10 ? YELLOW : RED; if (pw.cap <= 25 && !pw.charging && ((int)(now_t * 2)) % 2) bc = (Col){60, 20, 20}; outline(496, 28, 24, 11, DIM); rect(520, 31, 2, 5, DIM);
    int fw = pw.cap < 0 ? 0 : (pw.cap * 20 / 100); rect(498, 30, fw, 7, bc);
    txt(526, 30, 1, WHITE, "%d%%", pw.cap); const char *st = pw.charging ? "CHARGE" : pw.full ? "PLEINE" : "BATT"; txt(556, 30, 1, pw.charging ? GREEN : pw.full ? GREEN : DIM, "%s", st);
  }
  { MidiPort pp[16]; int np = midi_ports(pp, 16), ni = 0; for (int i = 0; i < np; i++) ni += pp[i].in;
    if (ni) txt(400, 30, 1, GREEN, "ECOUTE %d PORT%s", ni, ni > 1 ? "S" : ""); else txt(400, 30, 1, RED, "AUCUN PORT MIDI"); }
  if (alive) { double ph = fmod((double)c.ticks / 24.0, 1.0); rect(600, 26, 28, 14, (Col){40, 46, 54}); rect(600, 26, ph < 0.25 ? 28 : 6, 14, BLUE); }
}
static void footer(const char *a, const char *b) {
  if (pw.ok && pw.cap >= 0 && pw.cap <= 25 && !pw.charging && (pw.cap <= 10 || ((int)(now_t / 2)) % 2 == 0)) {   /* alerte batterie faible: alterne avec les aides (fixe sous 10%) */
    Col c = pw.cap <= 10 ? RED : YELLOW; rect(0, 450, SW, 30, (Col){60, 20, 20}); rect(0, 450, SW, 1, c);
    txt(12, 457, 2, c, "BATTERIE FAIBLE %d%%  -  BRANCHER LE CHARGEUR", pw.cap); return;
  }
  rect(0, 450, SW, 30, PANEL); rect(0, 450, SW, 1, LINE);
  txt(8, 454, 1, DIM, "%s", a); txt(8, 466, 1, DIM, "%s", b);
}
static const char *VIEWN[3] = {"IN", "OUT", "IN+OUT"};

static void page_log(void) {
  for (int d = 0; d < 2; d++) {
    int y = 52 + d * 20; txt(8, y, 2, *dircol(d), "%-3s", d ? "OUT" : "IN");
    txt(56, y, 2, WHITE, "NOTE %-5ld", cnt[d][0]); txt(206, y, 2, PURPLE, "CC %-5ld", cnt[d][1]);
    txt(338, y, 2, BLUE, "CLK %-6ld", cnt[d][2]); txt(494, y, 2, YELLOW, "TR %-3ld", cnt[d][3]);
  }
  rect(0, 92, SW, 1, LINE);
  txt(560, 52, 1, WHITE, "VUE %s", VIEWN[logview]); txt(560, 64, 1, showclk ? YELLOW : DIM, "CLK %s", showclk ? "AFFICHEE" : "CACHEE"); txt(560, 76, 1, DIM, "%d LIGNES", nlines);
  long tin = cnt[0][0] + cnt[0][1] + cnt[0][2] + cnt[0][3] + cnt[0][4]; RawCtr rc[8]; int nrc = midi_raw(rc, 8); long krx = 0; for (int i = 0; i < nrc; i++) krx += rc[i].rx;
  if (!tin && now_t > 3) {               /* diagnostic: aucun trafic entrant */
    rect(8, 100, 624, 92, PANEL); outline(8, 100, 624, 92, RED);
    txt(20, 110, 2, RED, "AUCUN SIGNAL MIDI EN ENTREE");
    txt(20, 136, 1, WHITE, "NOYAU USB (RX): %ld OCTET%s", krx, krx ? "S  >  LE NOYAU RECOIT MAIS L'APP VOIT 0" : "  >  LE BOITIER N'ENVOIE RIEN A LA CONSOLE");
    txt(20, 152, 1, DIM, "VERIFIER: LA SOURCE ENVOIE-T-ELLE (HORLOGE ACTIVEE)? BRANCHEE SUR LE BON PORT DU BOITIER?");
    txt(20, 166, 1, DIM, "VOYANT MIDI IN DU BOITIER ALLUME? SINON ROUTAGE DU BOITIER. VOIR PAGE PORTS.");
  }
  int rows = 22, top = 96; int total = 0; Line *vis[NL];
  for (int i = 0; i < nlines; i++) { Line *l = &lines[(lhead + i) % NL]; if (logview == 2 || l->dir == logview) vis[total++] = l; }
  int maxoff = total > rows ? total - rows : 0; if (scroll_off > maxoff) scroll_off = maxoff;
  int first = total - rows - scroll_off; if (first < 0) first = 0;
  for (int r = 0; r < rows && first + r < total; r++) {
    Line *l = vis[first + r]; int y = top + r * 16; Col c = WHITE;
    switch (l->cls) { case C_CC: c = PURPLE; break; case C_CLK: c = BLUE; break; case C_TRANS: c = YELLOW; break; case C_SYS: c = DIM; break; case C_OTHER: c = CYAN; break; }
    txt(8, y, 2, *dircol(l->dir), "%-3s", l->dir ? "OUT" : "IN"); txt(56, y, 2, DIM, "%8.3f", l->t); txt(158, y, 2, c, "%s", l->s);
  }
  if (scroll_off) txt(500, 96, 2, YELLOW, "-%d", scroll_off);
  char b[160]; sprintf(b, "SELECT VUE: %s   Y HORLOGE: %s   X EFFACER   HAUT/BAS DEFILER", VIEWN[logview], showclk ? "AFFICHEE" : "CACHEE");
  footer(b, "L1/R1 PAGE   SELECT+START QUITTER   TOUT EST RECU EN CONTINU");
}
static void page_cc_grid(void) {
  int d = ccview == 1; txt(8, 52, 2, WHITE, "CANAL %02d", ccch + 1); txt(130, 52, 2, *dircol(d), "%s", d ? "OUT" : "IN");
  const int cw = 38, chh = 42, x0 = 16, y0 = 76;
  for (int i = 0; i < 128; i++) {
    int x = x0 + (i % 16) * cw, y = y0 + (i / 16) * chh, v = ccv[d][ccch][i]; double age = vt - cct[d][ccch][i];
    rect(x, y, cw - 3, chh - 3, PANEL); if (v >= 0 && age < 0.35) outline(x, y, cw - 3, chh - 3, *dircol(d));
    txt(x + 2, y + 2, 1, DIM, "%d", i);
    if (v >= 0) { int h = v * (chh - 24) / 127; rect(x + 3, y + chh - 13 - h, cw - 9, h > 0 ? h : 1, *dircol(d)); txt(x + 2, y + chh - 11, 1, WHITE, "%d", v); }
    else txt(x + 2, y + chh - 11, 1, LINE, "-");
  }
}
static int trc_key(int i) { return trc[i].ch * 512 + trc[i].cc * 2 + trc[i].dir; }
static void page_cc_wave(void) {
  double W = WINS[winsel]; const int lx = 132, lw = 496, top = 52, avail = 392;
  int idx[MAXTR], m = 0; for (int i = 0; i < ntrc; i++) if (ccview == 2 || trc[i].dir == ccview) idx[m++] = i;
  for (int i = 1; i < m; i++) { int k = idx[i], j = i - 1; while (j >= 0 && trc_key(idx[j]) > trc_key(k)) { idx[j + 1] = idx[j]; j--; } idx[j + 1] = k; }   /* trie par canal puis CC */
  int lh = m <= 8 ? 48 : avail / m; if (lh < 22) lh = 22; int lanes = avail / lh; if (lanes > m) lanes = m;
  if (lane_off > m - lanes) lane_off = m > lanes ? m - lanes : 0; if (lane_off < 0) lane_off = 0;
  if (!m) txt(16, 200, 2, DIM, "EN ATTENTE DE CC...");
  for (int l = 0; l < lanes; l++) {
    Trace *x = &trc[idx[lane_off + l]]; int y = top + l * lh, big = lh >= 40; Col c = chcol(x->ch);
    rect(8, y, 624, lh - 2, PANEL); rect(8, y, 4, lh - 2, c);
    for (int k = (int)floor(vt - W) + 1; k <= (int)floor(vt); k++) rect(lx + (int)((k - (vt - W)) / W * lw), y, 1, lh - 2, (Col){32, 37, 44});
    int last = x->p[(x->h - 1 + TP) % TP].v;
    if (big) { txt(18, y + 4, 1, c, "CH%02d", x->ch + 1); txt(54, y + 4, 1, *dircol(x->dir), "%s", x->dir ? "OUT" : "IN"); txt(18, y + 18, 2, WHITE, "CC%d", x->cc); txt(94, y + 30, 1, c, "%d", last); }
    else { txt(18, y + (lh - 10) / 2, 1, c, "CH%02d", x->ch + 1); txt(54, y + (lh - 10) / 2, 1, WHITE, "CC%03d", x->cc); txt(96, y + (lh - 10) / 2, 1, c, "%3d", last); }
    int n = x->n, st = (x->h - n + TP) % TP, have = 0, px0 = lx, py0 = 0;
    for (int k = 0; k < n; k++) {
      double t = x->p[(st + k) % TP].t; int v = x->p[(st + k) % TP].v, yy = y + lh - 5 - v * (lh - 9) / 127;
      int px = lx + (int)((t - (vt - W)) / W * lw);
      if (px < lx) { py0 = yy; px0 = lx; have = 1; continue; }
      if (px > lx + lw) break;
      if (!have) { py0 = yy; px0 = px; have = 1; continue; }
      line(px0, py0, px, py0, c); line(px, py0, px, yy, c); px0 = px; py0 = yy;
    }
    if (have) line(px0, py0, lx + lw, py0, c);
    if (x->n && vt - x->p[(x->h - 1 + TP) % TP].t < 0.3) outline(8, y, 624, lh - 2, c);
  }
  if (m > lanes) txt(540, 442, 1, DIM, "%d-%d / %d", lane_off + 1, lane_off + lanes, m);
}
static void page_cc(void) { if (ccmode) page_cc_grid(); else page_cc_wave();
  char b[160]; sprintf(b, "SELECT VUE: %s   Y MODE: %s   X EFFACER   %s", VIEWN[ccview], ccmode ? "GRILLE" : "COURBES", ccmode ? "GAUCHE/DROITE CANAL" : "GAUCHE/DROITE FENETRE");
  char b2[160]; sprintf(b2, ccmode ? "BARRE = VALEUR 0-127   CADRE = CHANGEMENT RECENT" : "%d CC DETECTES (TRIES PAR CANAL)   FENETRE %.0f S   HAUT/BAS DEFILER", ntrc, WINS[winsel]); footer(b, b2); }
static void page_notes(void) {
  double W = WINS[winsel]; const int ax = 44, aw = 588, ay = 68, ah = 376; int d = noteview;
  int lo = 127, hi = 0; unsigned chmask = 0;
  for (int i = 0; i < nrn; i++) { NoteRec *r = &nrec[i]; if (d != 2 && r->dir != d) continue; if (r->t1 >= 0 && r->t1 < vt - W) continue; if (r->n < lo) lo = r->n; if (r->n > hi) hi = r->n; chmask |= 1u << r->ch; }
  if (hi < lo) { lo = 48; hi = 72; } lo -= 2; hi += 2; if (hi - lo < 23) { int c = (hi + lo) / 2; lo = c - 12; hi = c + 11; }
  static float plo = 48, phi = 72; if (lo < plo) plo = lo; else plo += (lo - plo) * 0.04f; if (hi > phi) phi = hi; else phi += (hi - phi) * 0.04f;
  int ilo = (int)floorf(plo), ihi = (int)ceilf(phi); if (ilo < 0) ilo = 0; if (ihi > 127) ihi = 127; int nr = ihi - ilo + 1; float rh = (float)ah / nr;
  /* legende: canaux presents dans la fenetre */
  txt(8, 53, 1, *(d == 2 ? &WHITE : dircol(d)), "%s", VIEWN[d]); int lgx = 64;
  for (int ch = 0; ch < 16; ch++) if (chmask >> ch & 1) { rect(lgx, 52, 10, 10, chcol(ch)); lgx = txt(lgx + 14, 53, 1, WHITE, "CH%02d", ch + 1) + 10; }
  if (!chmask) txt(64, 53, 1, DIM, "AUCUNE NOTE");
  for (int p = ilo; p <= ihi; p++) {
    int bl = p % 12 == 1 || p % 12 == 3 || p % 12 == 6 || p % 12 == 8 || p % 12 == 10; int y = ay + (int)((ihi - p) * rh), h = (int)((ihi - p + 1) * rh) - (int)((ihi - p) * rh);
    rect(ax, y, aw, h, bl ? (Col){15, 17, 21} : (Col){24, 28, 34}); if (p % 12 == 0) rect(ax, y + h - 1, aw, 1, LINE);
    rect(8, y, 33, h, bl ? (Col){28, 31, 36} : (Col){206, 210, 216}); rect(8, y + h - 1, 33, 1, (Col){60, 66, 74});
    if (p % 12 == 0 && h >= 8) { char nm[8]; note_name(p, nm); txt(12, y + h / 2 - 3, 1, (Col){40, 44, 50}, "%s", nm); }
  }
  for (int k = (int)floor(vt - W) + 1; k <= (int)floor(vt); k++) rect(ax + (int)((k - (vt - W)) / W * aw), ay, 1, ah, (Col){38, 44, 52});
  for (int i = 0; i < nrn; i++) {
    NoteRec *r = &nrec[i]; if (d != 2 && r->dir != d) continue; if (r->n < ilo || r->n > ihi) continue;
    double t1 = r->t1 < 0 ? vt : r->t1; if (t1 < vt - W) continue;
    double t0 = r->t0 < vt - W ? vt - W : r->t0; int x0 = ax + (int)((t0 - (vt - W)) / W * aw), x1 = ax + (int)((t1 - (vt - W)) / W * aw);
    int y = ay + (int)((ihi - r->n) * rh), h = (int)((ihi - r->n + 1) * rh) - (int)((ihi - r->n) * rh); if (h < 2) h = 2; int w = x1 - x0 < 2 ? 2 : x1 - x0;
    Col c = chcol(r->ch); int sh = 110 + r->vel * 145 / 127; c.r = c.r * sh / 255; c.g = c.g * sh / 255; c.b = c.b * sh / 255;
    rect(x0, y + 1, w, h - 1, c);
    if (d == 2 && r->dir) outline(x0, y + 1, w, h - 1, ORANGE);                 /* en vue IN+OUT, les notes OUT ont un cadre orange */
    if (r->t1 < 0) { rect(8, y, 33, h, chcol(r->ch)); if (w > 2 && h >= 6) outline(x0, y + 1, w, h - 1, WHITE); }
    if (h >= 9) { char nm[8]; note_name(r->n, nm); if (w >= (int)strlen(nm) * 6 + 4) txt(x0 + 2, y + 1 + (h - 8) / 2, 1, (Col){10, 12, 15}, "%s", nm); }
  }
  rect(ax + aw - 2, ay, 2, ah, WHITE);
  char b[160]; sprintf(b, "SELECT VUE: %s   GAUCHE/DROITE FENETRE: %.0f S   X EFFACER", VIEWN[d], W);
  footer(b, "COULEUR = CANAL MIDI (VOIR LEGENDE)   BARRE = NOTE, NOM AFFICHE   CLAVIER = NOTES TENUES");
}
static void clock_block(int d, int y) {
  ClockStat c; midi_get_clock(d, &c); int alive = c.have && now_t - c.last_t < 0.6;
  rect(8, y, 624, 190, PANEL); txt(16, y + 8, 2, *dircol(d), d ? "OUT" : "IN");
  if (!alive) { txt(16, y + 70, 3, DIM, "PAS D'HORLOGE"); if (!d) txt(16, y + 110, 1, DIM, "ATTENDRE LES MESSAGES F8 (24 PAR NOIRE)"); else txt(16, y + 110, 1, DIM, "ACTIVER CLOCK OUT DANS LA PAGE SEND"); return; }
  txt(16, y + 30, 5, WHITE, "%5.1f", c.bpm);
  if (c.running) icon_play(16, y + 78, 20, GREEN); else icon_stop(16, y + 78, 18, RED);
  txt(44, y + 82, 2, c.running ? GREEN : RED, c.running ? "PLAY" : "STOP");
  uint64_t st = c.pos / 6; txt(16, y + 106, 2, WHITE, "%3llu.%llu.%llu", (unsigned long long)(st / 16 + 1), (unsigned long long)(st / 4 % 4 + 1), (unsigned long long)(st % 4 + 1));
  txt(16, y + 124, 1, DIM, "MESURE.TEMPS.DOUBLE-CROCHE"); txt(16, y + 136, 1, DIM, "TICKS %llu", (unsigned long long)c.ticks);
  txt(16, y + 160, 1, DIM, "INTERVALLE %.2f MS   MIN %.2f   MAX %.2f", c.avg_ms, c.min_ms, c.max_ms);
  txt(16, y + 174, 1, c.jitter_pct < 2 ? GREEN : c.jitter_pct < 6 ? YELLOW : RED, "GIGUE %.1f%%", c.jitter_pct);
  dial(240, y + 70, 44, &c, *dircol(d));
  int hx = 300, hy = y + 20, hh = 120, hw = CLK_HIST * 3; rect(hx, hy, hw, hh, BG); rect(hx, hy + hh / 2, hw, 1, LINE);
  rect(hx, hy + hh / 4, hw, 1, (Col){30, 35, 42}); rect(hx, hy + 3 * hh / 4, hw, 1, (Col){30, 35, 42});
  int n = c.ivi < CLK_HIST ? c.ivi : CLK_HIST; double avg = c.avg_ms / 1000.0;
  for (int i = 0; i < n; i++) {
    double iv = c.iv[(c.ivi - n + i) % CLK_HIST], r = iv / avg - 1.0; if (r > 0.5) r = 0.5; if (r < -0.5) r = -0.5;
    Col col = fabs(r) < 0.05 ? GREEN : fabs(r) < 0.15 ? YELLOW : RED; rect(hx + i * 3, hy + hh / 2 - (int)(r * hh) - 1, 2, 3, col);
  }
  txt(hx, hy + hh + 6, 1, DIM, "REGULARITE DES %d DERNIERS TICKS (+-50%%)", CLK_HIST);
}
static void page_clock(void) {
  clock_block(0, 52); clock_block(1, 250);
  footer("X EFFACER (STATS, LOG, NOTES, CC)", "24 TICKS = UNE NOIRE   6 TICKS = UNE DOUBLE-CROCHE");
}
static const char *ROWN[8] = {"CANAL", "NOTE", "VELOCITE", "CC NUMERO", "CC VALEUR", "CLOCK OUT", "CLOCK BPM", "STICK > CC"};
static void page_send(void) {
  char v[8][24], nm[8]; note_name(snd_note, nm);
  sprintf(v[0], "%d", snd_ch + 1); sprintf(v[1], "%s (%d)", nm, snd_note); sprintf(v[2], "%d", snd_vel); sprintf(v[3], "%d", snd_ccn);
  sprintf(v[4], "%d", snd_ccv); sprintf(v[5], "%s", snd_clk ? "ON" : "OFF"); sprintf(v[6], "%.0f", snd_bpm); sprintf(v[7], "%s", snd_stick ? "ON" : "OFF");
  for (int i = 0; i < 8; i++) {
    int y = 54 + i * 24; if (i == snd_row) rect(8, y - 3, 360, 22, (Col){34, 40, 50});
    txt(16, y, 2, i == snd_row ? WHITE : DIM, "%-10s", ROWN[i]); txt(160, y, 2, i == snd_row ? ORANGE : WHITE, "%s", v[i]);
  }
  txt(16, 254, 2, WHITE, "A"); txt(48, 254, 2, DIM, "NOTE (TENIR)");
  txt(16, 276, 2, WHITE, "B"); txt(48, 276, 2, DIM, "ENVOYER LE CC");
  txt(16, 298, 2, WHITE, "X"); txt(48, 298, 2, DIM, "START");
  txt(16, 320, 2, WHITE, "Y"); txt(48, 320, 2, DIM, "STOP");
  txt(16, 342, 2, WHITE, "R2"); txt(48, 342, 2, DIM, "CONTINUE");
  txt(16, 364, 2, WHITE, "L2"); txt(48, 364, 2, DIM, "TOUT COUPER (CC123)");
  txt(390, 54, 2, DIM, "STICK"); txt(390, 78, 2, WHITE, "X %4d", (int)lroundf((sx + 1) * 63.5f)); txt(390, 100, 2, WHITE, "Y %4d", (int)lroundf((1 - sy) * 63.5f));
  rect(390, 130, 100, 100, PANEL); outline(390, 130, 100, 100, LINE); rect(390 + 50 + (int)(sx * 46) - 3, 130 + 50 + (int)(sy * 46) - 3, 7, 7, ORANGE);
  txt(390, 240, 1, DIM, "STICK > CC: X=CC%d  Y=CC%d", snd_ccn, snd_ccn + 1 & 127);
  footer("HAUT/BAS CHOISIR   GAUCHE/DROITE CHANGER   SELECT+X EFFACER", "TOUT CE QUI EST ENVOYE APPARAIT AUSSI EN OUT DANS LE LOG");
}
/* suivi par carte USB: debit des octets recus par le noyau, depuis quand l'appareil est la */
static long rx_last[8], rx_now[8]; static double rx_chg[8], rx_seen[8], rx_rate[8], rx_t; static int rx_card_seen[8];
static void update_rx(void) {
  if (now_t - rx_t < 0.5) return; double dt = now_t - rx_t; rx_t = now_t;
  RawCtr r[8]; int n = midi_raw(r, 8); int present[8] = {0};
  for (int i = 0; i < n; i++) { int c = r[i].card & 7; present[c] = 1;
    if (!rx_card_seen[c]) { rx_card_seen[c] = 1; rx_seen[c] = now_t; rx_chg[c] = 0; rx_last[c] = r[i].rx; rx_rate[c] = 0; }
    if (r[i].rx != rx_last[c]) { rx_chg[c] = now_t; rx_rate[c] = rx_rate[c] * 0.5 + 0.5 * (r[i].rx - rx_last[c]) / dt; rx_last[c] = r[i].rx; } else rx_rate[c] *= 0.7;
    rx_now[c] = r[i].rx; }
  for (int c = 0; c < 8; c++) if (!present[c]) rx_card_seen[c] = 0;
}
static void page_ports(void) {
  txt(8, 52, 2, WHITE, "MOTEUR"); txt(112, 52, 2, GREEN, "%s", midi_status());
  MidiPort p[16]; int n = midi_ports(p, 16); RawCtr r[8]; int nr = midi_raw(r, 8);
  int shown = 0, seen_cl[16], nseen = 0;
  if (!n) { rect(8, 80, 624, 60, PANEL); outline(8, 80, 624, 60, RED); txt(20, 92, 2, RED, "AUCUN APPAREIL MIDI"); txt(20, 116, 1, DIM, "BRANCHER UN APPAREIL USB-MIDI: IL SERA RELIE AUTOMATIQUEMENT."); }
  for (int i = 0; i < n && shown < 3; i++) {
    int dup = 0; for (int k = 0; k < nseen; k++) if (seen_cl[k] == p[i].cl) dup = 1; if (dup) continue; seen_cl[nseen++] = p[i].cl;   /* une carte par appareil */
    int y = 80 + shown * 96; shown++; int c = p[i].card >= 0 ? (p[i].card & 7) : -1; long rx = 0, tx = 0; int has = 0;
    if (c >= 0) for (int k = 0; k < nr; k++) if ((r[k].card & 7) == c) { rx = r[k].rx; tx = r[k].tx; has = 1; }
    double since = c >= 0 ? now_t - rx_seen[c] : 99, quiet = c >= 0 ? now_t - rx_chg[c] : 99;
    Col st; const char *msg; char det[96];
    if (c < 0) { st = GREEN; msg = "SOURCE SIMULEE"; sprintf(det, "MODE DEMO"); }
    else if (rx > rx_last[c] || (rx > 0 && quiet < 2.0)) { st = GREEN; msg = "ENVOIE"; sprintf(det, "%.0f OCTETS/S  -  %ld OCTETS RECUS", rx_rate[c], rx); }
    else if (rx > 0) { st = YELLOW; msg = "SILENCE"; sprintf(det, "PLUS RIEN DEPUIS %.0f S  -  %ld OCTETS RECUS AU TOTAL", quiet, rx); }
    else if (since < 5) { st = DIM; msg = "ATTENTE"; sprintf(det, "BRANCHE DEPUIS %.0f S, RIEN RECU POUR L'INSTANT", since); }
    else { st = RED; msg = "MUET"; sprintf(det, "AUCUN OCTET RECU DEPUIS %.0f S (RX NOYAU = 0)", since); }
    rect(8, y, 624, 90, PANEL); rect(8, y, 5, 90, st);
    txt(24, y + 8, 2, WHITE, "%.24s", p[i].client[0] ? p[i].client : p[i].name);
    if (c >= 0) { char un[40] = ""; int sp = 0, hubs = 0; if (midi_usb_path(c, un, sizeof un, &sp)) { for (const char *q = un; *q; q++) if (*q == '.') hubs++;
        txt(24 + 12 * 12, y + 8, 1, CYAN, "USB %s", un); txt(24 + 12 * 12, y + 20, 1, DIM, "%d HUB%s  %d MBIT/S", hubs, hubs > 1 ? "S" : "", sp); }
      else txt(24 + 12 * 12, y + 8, 1, DIM, "USB ?"); txt(500, y + 8, 1, DIM, "CARTE %d  ALSA %d:%d", c, p[i].cl, p[i].po); }
    txt(24, y + 34, 2, DIM, "ENTREE"); rect(124, y + 36, 12, 12, st); txt(144, y + 34, 2, st, "%s", msg);
    txt(124, y + 54, 1, st, "%s", det);
    txt(24, y + 70, 2, DIM, "SORTIE"); rect(124, y + 72, 12, 12, p[i].out ? ORANGE : LINE); txt(144, y + 70, 2, p[i].out ? ORANGE : DIM, p[i].out ? "PRETE" : "NON RELIEE");
    if (has) txt(300, y + 74, 1, DIM, "%ld OCTETS ENVOYES", tx);
    if (st.r == RED.r && st.g == RED.g && c >= 0) { txt(300, y + 30, 1, RED, "HUB ALIMENTE AVANT LE BRANCHEMENT?"); txt(300, y + 42, 1, RED, "ALIMENTER LE HUB, LE BRANCHER, PUIS LE MIO"); }
  }
  int yy = 80 + (shown ? shown : 1) * 96 + (n ? 0 : -36);
  txt(8, yy, 2, WHITE, "BOUCLE OUT>IN"); txt(200, yy, 2, midi_get_loopback() ? YELLOW : DIM, "%s", midi_get_loopback() ? "ACTIVE" : "COUPEE");
  txt(8, yy + 22, 2, WHITE, "RESET USB"); if (now_t - reset_t < 6) txt(140, yy + 22, 2, YELLOW, "ENVOYE (%d APPAREIL) - REVENIR DANS 5 S", reset_n); else txt(140, yy + 22, 2, DIM, "B = DEBRANCHER/REBRANCHER LOGICIEL");
  if (pw.ok) {
    txt(8, 414, 1, WHITE, "ALIMENTATION");
    txt(100, 414, 1, pw.charging ? GREEN : DIM, "BATTERIE %d%%  %.2f V  %.0f MA  %s", pw.cap, pw.volt, pw.amp, pw.charging ? "EN CHARGE" : pw.full ? "PLEINE" : "EN DECHARGE");
    if (pw.usb_present || pw.usb_online) txt(8, 428, 1, GREEN, "ENTREE USB: ALIMENTATION EXTERNE DETECTEE - LA CONSOLE %s", pw.charging ? "EST ALIMENTEE PAR LE PORT USB" : "NE CHARGE PAS");
    else txt(8, 428, 1, YELLOW, "ENTREE USB: AUCUNE ALIMENTATION EXTERNE - LA CONSOLE ALIMENTE LE PORT USB EN %.1f V (MODE HOTE %s)", pw.vbus, pw.host ? "ACTIF" : "INACTIF");
  }
  footer("A BOUCLE (AUTO-TEST)   B RESET USB DES APPAREILS MIDI   X EFFACER", "ENVOIE = DES OCTETS ARRIVENT DU NOYAU   MUET = RELIE MAIS RIEN RECU   TOUT SE DETECTE SEUL");
}

/* ---------- logique par page ---------- */
static void note_off_held(void) { if (held_note >= 0) { uint8_t m[3] = {(uint8_t)(0x80 | held_ch), (uint8_t)held_note, 0}; midi_send(m, 3); held_note = -1; } }
static void logic(void) {
  if (pressed(B_R1)) { page = (page + 1) % NPAGES; }
  if (pressed(B_L1)) { page = (page + NPAGES - 1) % NPAGES; }
  static int start_combo;                               /* Start seul = pause (au relachement); Start+Select = quitter */
  if (pressed(B_START)) start_combo = 0;
  if ((held & B_START) && (held & (B_SEL | B_MENU))) start_combo = 1;
  if ((held & B_START) && (held & B_SEL)) quit = 1;
  if (pressed(B_SEL)) { if (page == P_LOG) logview = (logview + 1) % 3; else if (page == P_CC) ccview = (ccview + 1) % 3; else if (page == P_NOTES) noteview = (noteview + 1) % 3; }
  if (pressed(B_X) && (page != P_SEND || (held & B_SEL))) clear_all();            /* EFFACER: X sur toutes les pages (SEND: Select+X) */
  if (page == P_LOG) { if (pressed(B_Y)) showclk ^= 1; if (repeat(B_UP)) scroll_off++; if (repeat(B_DOWN) && scroll_off) scroll_off--; }
  if (page == P_CC) { if (pressed(B_Y)) ccmode ^= 1;
    if (ccmode) { if (repeat(B_LEFT)) ccch = (ccch + 15) & 15; if (repeat(B_RIGHT)) ccch = (ccch + 1) & 15; }
    else { if (pressed(B_LEFT) && winsel > 0) winsel--; if (pressed(B_RIGHT) && winsel < 3) winsel++; if (repeat(B_UP) && lane_off) lane_off--; if (repeat(B_DOWN)) lane_off++; } }
  if (page == P_NOTES) { if (pressed(B_LEFT) && winsel > 0) winsel--; if (pressed(B_RIGHT) && winsel < 3) winsel++; }
    if (page == P_PORTS) { if (pressed(B_A)) midi_set_loopback(!midi_get_loopback()); if (pressed(B_B)) { reset_n = midi_usb_reset(); reset_t = now_t; } }
  if (page == P_SEND) {
    if (repeat(B_UP)) snd_row = (snd_row + 7) % 8; if (repeat(B_DOWN)) snd_row = (snd_row + 1) % 8;
    int dl = repeat(B_LEFT) ? -1 : repeat(B_RIGHT) ? 1 : 0;
    if (dl) switch (snd_row) {
      case 0: snd_ch = (snd_ch + dl + 16) & 15; break;
      case 1: snd_note = (snd_note + dl + 128) & 127; break;
      case 2: snd_vel += dl; if (snd_vel < 1) snd_vel = 1; if (snd_vel > 127) snd_vel = 127; break;
      case 3: snd_ccn = (snd_ccn + dl + 128) & 127; break;
      case 4: snd_ccv += dl; if (snd_ccv < 0) snd_ccv = 0; if (snd_ccv > 127) snd_ccv = 127; break;
      case 5: snd_clk = !snd_clk; midi_clock_out(snd_clk, snd_bpm); break;
      case 6: snd_bpm += dl; if (snd_bpm < 20) snd_bpm = 20; if (snd_bpm > 300) snd_bpm = 300; midi_clock_out(snd_clk, snd_bpm); break;
      case 7: snd_stick = !snd_stick; last_sx = last_sy = -1; break;
    }
    if (pressed(B_A)) { held_ch = snd_ch; held_note = snd_note; uint8_t m[3] = {(uint8_t)(0x90 | snd_ch), (uint8_t)snd_note, (uint8_t)snd_vel}; midi_send(m, 3); }
    if (released(B_A)) note_off_held();
    if (pressed(B_B)) { uint8_t m[3] = {(uint8_t)(0xB0 | snd_ch), (uint8_t)snd_ccn, (uint8_t)snd_ccv}; midi_send(m, 3); }
    if (pressed(B_X) && !(held & B_SEL)) { uint8_t m = 0xFA; midi_send(&m, 1); }
    if (pressed(B_Y)) { uint8_t m = 0xFC; midi_send(&m, 1); }
    if (pressed(B_R2)) { uint8_t m = 0xFB; midi_send(&m, 1); }
    if (pressed(B_L2)) { uint8_t m[3] = {(uint8_t)(0xB0 | snd_ch), 123, 0}; midi_send(m, 3); }
    if (snd_stick) {
      int vx = (int)lroundf((sx + 1) * 63.5f), vy = (int)lroundf((1 - sy) * 63.5f); if (vx < 0) vx = 0; if (vx > 127) vx = 127; if (vy < 0) vy = 0; if (vy > 127) vy = 127;
      if (vx != last_sx) { uint8_t m[3] = {(uint8_t)(0xB0 | snd_ch), (uint8_t)snd_ccn, (uint8_t)vx}; midi_send(m, 3); last_sx = vx; }
      if (vy != last_sy) { uint8_t m[3] = {(uint8_t)(0xB0 | snd_ch), (uint8_t)((snd_ccn + 1) & 127), (uint8_t)vy}; midi_send(m, 3); last_sy = vy; }
    }
  }
}
static void draw(void) {
  SDL_SetRenderDrawColor(ren, BG.r, BG.g, BG.b, 255); SDL_RenderClear(ren);
  switch (page) { case P_LOG: page_log(); break; case P_CC: page_cc(); break; case P_NOTES: page_notes(); break; case P_CLOCK: page_clock(); break; case P_SEND: page_send(); break; default: page_ports(); }
  header();
}

int main(int argc, char **argv) {
  int demo = 0, full = 0, scale = 1; const char *shotdir = NULL;
  for (int i = 1; i < argc; i++) { if (!strcmp(argv[i], "--demo")) demo = 1; else if (!strcmp(argv[i], "--fullscreen")) full = 1; else if (!strcmp(argv[i], "--scale") && i + 1 < argc) scale = atoi(argv[++i]); else if (!strcmp(argv[i], "--shots") && i + 1 < argc) shotdir = argv[++i]; }
  memset(ccv, -1, sizeof ccv);
  for (int i = 1; i < argc; i++) if (!strcmp(argv[i], "--selftest")) {   /* OUT -> Midi Through -> IN, sans ecran */
    int mode = midi_open(0); printf("moteur: %s\n", midi_status()); midi_set_loopback(1);
    double t = midi_now() + 2.5; while (midi_now() < t) { MidiMsg m; while (midi_pop(&m)); SDL_Delay(20); }
    uint8_t n[3] = {0x90, 60, 100}, f[3] = {0x80, 60, 0}, c[3] = {0xB0, 74, 99}, s = 0xFA, p = 0xFC;
    midi_send(n, 3); midi_send(f, 3); midi_send(c, 3); midi_send(&s, 1); midi_send(&p, 1); midi_clock_out(1, 120);
    int out[2] = {0}, in[2] = {0}, clk[2] = {0}; t = midi_now() + 2.0;
    while (midi_now() < t) { MidiMsg m; while (midi_pop(&m)) { (m.dir ? out : in)[m.b[0] == 0xF8 ? 1 : 0]++; (void)clk; } SDL_Delay(5); }
    ClockStat ci, co; midi_get_clock(0, &ci); midi_get_clock(1, &co); midi_clock_out(0, 120);
    printf("OUT: %d msgs + %d ticks | IN: %d msgs + %d ticks\n", out[0], out[1], in[0], in[1]);
    printf("horloge OUT %.1f BPM gigue %.2f%% | IN %.1f BPM gigue %.2f%%\n", co.bpm, co.jitter_pct, ci.bpm, ci.jitter_pct);
    midi_close(); return mode < 0; }
  for (int i = 1; i < argc; i++) if (!strcmp(argv[i], "--usbreset")) { midi_open(0); SDL_Delay(1500); printf("reset de %d appareil(s)\n", midi_usb_reset()); SDL_Delay(4500); midi_close(); return 0; }
  if (shotdir) { setenv("SDL_VIDEODRIVER", "dummy", 1); demo = 1; }
  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_JOYSTICK) != 0) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
  SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
  SDL_Window *win = NULL; SDL_Surface *shot = NULL;
  if (shotdir) { shot = SDL_CreateRGBSurfaceWithFormat(0, SW, SH, 32, SDL_PIXELFORMAT_ARGB8888); ren = SDL_CreateSoftwareRenderer(shot); }
  else {
    win = SDL_CreateWindow("MIDI MONITOR", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, SW * scale, SH * scale, SDL_WINDOW_RESIZABLE | (full ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0));
    ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_PRESENTVSYNC) : NULL; if (!ren && win) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    if (ren) SDL_RenderSetLogicalSize(ren, SW, SH);
  }
  if (!ren) { fprintf(stderr, "renderer: %s\n", SDL_GetError()); return 1; }
  SDL_ShowCursor(SDL_DISABLE); font_init(); open_pads();
  int mode = midi_open(demo); fprintf(stderr, "midi: %s\n", midi_status()); (void)mode;

  if (shotdir) {                                    /* captures d'écran des 6 pages (mode démo) */
    char path[256]; double tend = 0; pw = (Power){.ok = 1, .cap = 22, .volt = 3.82, .amp = 414, .host = 1, .vbus = 5.0}; strcpy(pw.status, "Discharging"); static int fakepw = 1; (void)fakepw;
    for (int pg = 0; pg < NPAGES; pg++) {
      page = pg; if (pg == P_SEND) { snd_clk = 1; midi_clock_out(1, 120); showclk = 0; }
      tend += 2.5; while (midi_now() < tend) { MidiMsg m; while (midi_pop(&m)) apply(&m); SDL_Delay(5); }
      now_t = vt = midi_now(); draw(); snprintf(path, sizeof path, "%s/page%d_%s.bmp", shotdir, pg, PNAME[pg]); SDL_SaveBMP(shot, path);
    }
    midi_close(); return 0;
  }
  while (!quit) {
    SDL_Event e; while (SDL_PollEvent(&e)) {
      if (e.type == SDL_QUIT) quit = 1; else if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE) quit = 1;
      else if (e.type == SDL_CONTROLLERDEVICEADDED || e.type == SDL_JOYDEVICEADDED) open_pads();
      else if (e.type == SDL_CONTROLLERDEVICEREMOVED && pad) { SDL_GameControllerClose(pad); pad = NULL; }
    }
    now_t = midi_now(); if (!paused) vt = now_t; update_rx(); update_power(); poll_input(); logic();
    MidiMsg m; int k = 0; while (midi_pop(&m) && k++ < 2000) if (!paused) apply(&m);
    draw(); SDL_RenderPresent(ren); SDL_Delay(8);
  }
  note_off_held(); midi_clock_out(0, 120); midi_close(); SDL_Quit(); return 0;
}
