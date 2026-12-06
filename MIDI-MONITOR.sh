#!/bin/bash
# MIDI MONITOR - lanceur ROCKNIX (dossier midimon/ a cote de ce script)
cd "$(dirname "$0")/midimon" || exit 1
./midimon --fullscreen > log.txt 2>&1
