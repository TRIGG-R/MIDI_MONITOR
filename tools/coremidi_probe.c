/* Sonde CoreMIDI (Mac): liste les ports MIDI et affiche le trafic recu par source pendant N secondes.
   cc -o /tmp/probe coremidi_probe.c -framework CoreMIDI -framework CoreFoundation && /tmp/probe 8 */
#include <CoreMIDI/CoreMIDI.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
static int counts[64], nsrc;
static void rd(const MIDIPacketList *pl, void *rc, void *src) {
  int id = (int)(long)src; const MIDIPacket *p = &pl->packet[0];
  for (UInt32 i = 0; i < pl->numPackets; i++) { for (int k = 0; k < p->length; k++) if (p->data[k] != 0xF8) { printf("  [%d] %02X\n", id, p->data[k]); } else counts[id]++; p = MIDIPacketNext(p); }
}
int main(int argc, char **argv) {
  int secs = argc > 1 ? atoi(argv[1]) : 8; MIDIClientRef c; MIDIClientCreate(CFSTR("probe"), NULL, NULL, &c);
  MIDIPortRef in; MIDIInputPortCreate(c, CFSTR("in"), rd, NULL, &in);
  nsrc = (int)MIDIGetNumberOfSources(); printf("%d sources, %d destinations\n", nsrc, (int)MIDIGetNumberOfDestinations());
  for (int i = 0; i < nsrc && i < 64; i++) {
    MIDIEndpointRef e = MIDIGetSource(i); CFStringRef n = NULL; char b[128] = "?"; MIDIObjectGetStringProperty(e, kMIDIPropertyDisplayName, &n);
    if (n) { CFStringGetCString(n, b, sizeof b, kCFStringEncodingUTF8); CFRelease(n); } printf("source %d: %s\n", i, b); MIDIPortConnectSource(in, e, (void *)(long)i);
  }
  sleep(secs); for (int i = 0; i < nsrc; i++) printf("source %d: %d clock ticks (F8) en %d s\n", i, counts[i], secs); return 0;
}
