// refrender: offline reference renderer for a VST2 synth, driven by a timed MIDI / SysEx script.
//   refrender PLUGIN.so SCRIPT OUT.f32 [SCRIPT OUT.f32 ...]
// SCRIPT lines: "<ms> <hex bytes...>" (a channel message or a whole SysEx F0..F7), "<ms> end".
// OUT.f32: raw interleaved stereo float32 at 44100 Hz. Several pairs share one plugin instance (one boot).
#include <dlfcn.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include "vst2.h"

static const int RATE = 44100, BLOCK = 64;

static intptr_t master(AEffect *, int32_t op, int32_t, intptr_t, void *, float)
{
    switch (op) {
    case audioMasterVersion: return 2400;
    case audioMasterGetSampleRate: return RATE;
    case audioMasterGetBlockSize: return BLOCK;
    case audioMasterGetCurrentProcessLevel: return kVstProcessLevelOffline;
    default: return 0;
    }
}

struct Ev { long frame; std::vector<unsigned char> b; };

int main(int argc, char **argv)
{
    if (argc < 4 || (argc & 1)) { fprintf(stderr, "usage: refrender plugin.so script out.f32 [...]\n"); return 2; }
    void *lib = dlopen(argv[1], RTLD_NOW);
    if (!lib) { fprintf(stderr, "%s\n", dlerror()); return 1; }
    typedef AEffect *(*Main)(audioMasterCallback);
    Main entry = (Main)dlsym(lib, "VSTPluginMain");
    if (!entry) { fprintf(stderr, "no VSTPluginMain\n"); return 1; }
    AEffect *fx = entry(master);
    if (!fx) return 1;
    fx->dispatcher(fx, effOpen, 0, 0, 0, 0);
    fx->dispatcher(fx, effSetSampleRate, 0, 0, 0, RATE);
    fx->dispatcher(fx, effSetBlockSize, 0, BLOCK, 0, 0);
    fx->dispatcher(fx, effMainsChanged, 0, 1, 0, 0);

    std::vector<std::vector<float>> in(fx->numInputs, std::vector<float>(BLOCK)), out(fx->numOutputs, std::vector<float>(BLOCK));
    std::vector<float *> ip, op;
    for (auto &v : in) ip.push_back(v.data());
    for (auto &v : out) op.push_back(v.data());

    auto block = [&] { fx->processReplacing(fx, ip.data(), op.data(), BLOCK); };
    for (int i = 0; i < RATE * 2 / BLOCK; i++) block();       // let the DSP boot

    for (int a = 2; a + 1 < argc; a += 2) {
        std::ifstream f(argv[a]);
        if (!f) { perror(argv[a]); return 1; }
        std::vector<Ev> ev;
        long end = 0;
        for (std::string line; std::getline(f, line);) {
            std::istringstream s(line);
            double ms;
            std::string w;
            if (!(s >> ms >> w)) continue;
            Ev e;
            e.frame = (long)(ms * RATE / 1000.0);
            if (w == "end") { end = e.frame; continue; }
            do e.b.push_back((unsigned char)strtoul(w.c_str(), 0, 16)); while (s >> w);
            ev.push_back(e);
        }
        std::stable_sort(ev.begin(), ev.end(), [](const Ev &x, const Ev &y) { return x.frame < y.frame; });
        FILE *o = fopen(argv[a + 1], "wb");
        if (!o) { perror(argv[a + 1]); return 1; }
        size_t next = 0;
        for (long pos = 0; pos < end; pos += BLOCK) {
            while (next < ev.size() && ev[next].frame < pos + BLOCK) {
                Ev &e = ev[next++];
                VstMidiEvent m = {};
                VstMidiSysexEvent x = {};
                VstEvents list = {};
                list.numEvents = 1;
                int delta = (int)std::max(0L, e.frame - pos);
                if (e.b[0] == 0xF0) {
                    x.type = kVstSysExType; x.byteSize = sizeof x; x.deltaFrames = delta;
                    x.dumpBytes = (int)e.b.size(); x.sysexDump = (char *)e.b.data();
                    list.events[0] = (VstEvent *)&x;
                } else {
                    m.type = kVstMidiType; m.byteSize = sizeof m; m.deltaFrames = delta;
                    memcpy(m.midiData, e.b.data(), std::min<size_t>(3, e.b.size()));
                    list.events[0] = (VstEvent *)&m;
                }
                fx->dispatcher(fx, effProcessEvents, 0, 0, &list, 0);
            }
            block();
            float st[BLOCK * 2];
            for (int i = 0; i < BLOCK; i++) { st[2 * i] = out[0][i]; st[2 * i + 1] = out[1][i]; }
            fwrite(st, sizeof(float), BLOCK * 2, o);
        }
        fclose(o);
    }
    fflush(0);
    _Exit(0);   // the plugin's threads do not always end cleanly
}
