/* The PC program for every VariOS synth. It asks the connected synth what it is, then lays it out by the synth's
 * description file (vs_look.h). Everything else (controls, patches, bank) comes from the synth itself. */
#ifndef VS_APP_H
#define VS_APP_H

/* options: --port TEXT (part of the MIDI port name, default "VariOS MIDI"), --velocity N (computer keyboard,
 * 1..127; also set in the window and remembered for all synths), --midi-from C:P (a MIDI keyboard: ALSA source,
 * number or client name, repeatable), --midi-list (print the sources and exit), --screenshot FILE.png, --tab N
 * (the tab shown first, -1 = Settings), --looks DIR (description files, searched first; repeatable),
 * --look FILE (use this description whatever synth answers) */
int vs_app_run(int argc, char **argv);

#endif
