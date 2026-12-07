/*
 * vst2.h - minimal clean-room VST 2.4 plugin interface.
 *
 * Reconstructed from publicly documented ABI descriptions (the same route
 * taken by the "vestige" header used in Linux audio software). This file
 * contains no code from the Steinberg VST SDK, whose distribution ended in
 * 2018. Only what a host needs is declared here.
 */
#ifndef VST2_H
#define VST2_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define VST2_MAGIC 0x56737450 /* 'VstP' */

struct AEffect;

typedef intptr_t (*audioMasterCallback)(struct AEffect *effect, int32_t opcode,
                                        int32_t index, intptr_t value,
                                        void *ptr, float opt);

typedef struct AEffect {
    int32_t   magic;            /* VST2_MAGIC */
    intptr_t (*dispatcher)(struct AEffect *, int32_t opcode, int32_t index,
                           intptr_t value, void *ptr, float opt);
    void     (*process)(struct AEffect *, float **in, float **out, int32_t n); /* deprecated */
    void     (*setParameter)(struct AEffect *, int32_t index, float value);
    float    (*getParameter)(struct AEffect *, int32_t index);

    int32_t   numPrograms;
    int32_t   numParams;
    int32_t   numInputs;
    int32_t   numOutputs;
    int32_t   flags;

    intptr_t  resvd1;
    intptr_t  resvd2;

    int32_t   initialDelay;
    int32_t   realQualities;    /* deprecated */
    int32_t   offQualities;     /* deprecated */
    float     ioRatio;          /* deprecated */

    void     *object;
    void     *user;

    int32_t   uniqueID;
    int32_t   version;

    void     (*processReplacing)(struct AEffect *, float **in, float **out, int32_t n);
    void     (*processDoubleReplacing)(struct AEffect *, double **in, double **out, int32_t n);

    char      future[56];
} AEffect;

/* AEffect::flags */
#define effFlagsHasEditor           (1 << 0)
#define effFlagsCanReplacing        (1 << 4)
#define effFlagsProgramChunks       (1 << 5)
#define effFlagsIsSynth             (1 << 8)
#define effFlagsNoSoundInStop       (1 << 9)
#define effFlagsCanDoubleReplacing  (1 << 12)

/* opcodes passed to AEffect::dispatcher */
enum {
    effOpen = 0,
    effClose,
    effSetProgram,
    effGetProgram,
    effSetProgramName,
    effGetProgramName,
    effGetParamLabel,
    effGetParamDisplay,
    effGetParamName,
    effGetVu_deprecated,
    effSetSampleRate,
    effSetBlockSize,
    effMainsChanged,
    effEditGetRect,
    effEditOpen,
    effEditClose,
    effEditDraw_deprecated,
    effEditMouse_deprecated,
    effEditKey_deprecated,
    effEditIdle,
    effEditTop_deprecated,
    effEditSleep_deprecated,
    effIdentify_deprecated,
    effGetChunk,
    effSetChunk,

    effProcessEvents = 25,
    effCanBeAutomated,
    effString2Parameter,
    effGetNumProgramCategories_deprecated,
    effGetProgramNameIndexed,
    effCopyProgram_deprecated,
    effConnectInput_deprecated,
    effConnectOutput_deprecated,
    effGetInputProperties,
    effGetOutputProperties,
    effGetPlugCategory,
    effGetCurrentPosition_deprecated,
    effGetDestinationBuffer_deprecated,
    effOfflineNotify,
    effOfflinePrepare,
    effOfflineRun,
    effProcessVarIo,
    effSetSpeakerArrangement,
    effSetBlockSizeAndSampleRate_deprecated,
    effSetBypass,
    effGetEffectName,
    effGetErrorText_deprecated,
    effGetVendorString,
    effGetProductString,
    effGetVendorVersion,
    effVendorSpecific,
    effCanDo,
    effGetTailSize,
    effIdle_deprecated,
    effGetIcon_deprecated,
    effSetViewPosition_deprecated,
    effGetParameterProperties,
    effKeysRequired_deprecated,
    effGetVstVersion,
    effEditKeyDown,
    effEditKeyUp,
    effSetEditKnobMode,
    effGetMidiProgramName,
    effHasMidiProgramsChanged,
    effGetMidiProgramCategory,
    effGetMidiKeyName,
    effBeginSetProgram,
    effEndSetProgram,
    effGetSpeakerArrangement,
    effShellGetNextPlugin,
    effStartProcess,
    effStopProcess,
    effSetTotalSampleToProcess,
    effSetPanLaw,
    effBeginLoadBank,
    effBeginLoadProgram,
    effSetProcessPrecision,
    effGetNumMidiInputChannels,
    effGetNumMidiOutputChannels
};

/* opcodes the plugin passes back to audioMasterCallback */
enum {
    audioMasterAutomate = 0,
    audioMasterVersion,
    audioMasterCurrentId,
    audioMasterIdle,
    audioMasterPinConnected_deprecated,
    audioMasterUnused5,
    audioMasterWantMidi_deprecated,
    audioMasterGetTime,
    audioMasterProcessEvents,
    audioMasterSetTime_deprecated,
    audioMasterTempoAt_deprecated,
    audioMasterGetNumAutomatableParameters_deprecated,
    audioMasterGetParameterQuantization_deprecated,
    audioMasterIOChanged,
    audioMasterNeedIdle_deprecated,
    audioMasterSizeWindow,
    audioMasterGetSampleRate,
    audioMasterGetBlockSize,
    audioMasterGetInputLatency,
    audioMasterGetOutputLatency,
    audioMasterGetPreviousPlug_deprecated,
    audioMasterGetNextPlug_deprecated,
    audioMasterWillReplaceOrAccumulate_deprecated,
    audioMasterGetCurrentProcessLevel,
    audioMasterGetAutomationState,
    audioMasterOfflineStart,
    audioMasterOfflineRead,
    audioMasterOfflineWrite,
    audioMasterOfflineGetCurrentPass,
    audioMasterOfflineGetCurrentMetaPass,
    audioMasterSetOutputSampleRate_deprecated,
    audioMasterGetOutputSpeakerArrangement_deprecated,
    audioMasterGetVendorString,
    audioMasterGetProductString,
    audioMasterGetVendorVersion,
    audioMasterVendorSpecific,
    audioMasterSetIcon_deprecated,
    audioMasterCanDo,
    audioMasterGetLanguage,
    audioMasterOpenWindow_deprecated,
    audioMasterCloseWindow_deprecated,
    audioMasterGetDirectory,
    audioMasterUpdateDisplay,
    audioMasterBeginEdit,
    audioMasterEndEdit,
    audioMasterOpenFileSelector,
    audioMasterCloseFileSelector
};

/* process levels reported for audioMasterGetCurrentProcessLevel */
enum {
    kVstProcessLevelUnknown = 0,
    kVstProcessLevelUser,
    kVstProcessLevelRealtime,
    kVstProcessLevelPrefetch,
    kVstProcessLevelOffline
};

/* editor geometry, as filled in by effEditGetRect */
typedef struct ERect {
    int16_t top, left, bottom, right;
} ERect;

/* events */
#define kVstMidiType  1
#define kVstSysExType 6

typedef struct VstEvent {
    int32_t type;
    int32_t byteSize;
    int32_t deltaFrames;
    int32_t flags;
    char    data[16];
} VstEvent;

typedef struct VstMidiEvent {
    int32_t type;        /* kVstMidiType */
    int32_t byteSize;    /* sizeof(VstMidiEvent) */
    int32_t deltaFrames;
    int32_t flags;
    int32_t noteLength;
    int32_t noteOffset;
    char    midiData[4];
    char    detune;
    char    noteOffVelocity;
    char    reserved1, reserved2;
} VstMidiEvent;

/* SysEx: the host owns sysexDump and keeps it alive for the block. */
typedef struct VstMidiSysexEvent {
    int32_t  type;        /* kVstSysExType */
    int32_t  byteSize;    /* sizeof(VstMidiSysexEvent) */
    int32_t  deltaFrames;
    int32_t  flags;
    int32_t  dumpBytes;   /* bytes in sysexDump, F0 and F7 included */
    intptr_t resvd1;
    char    *sysexDump;
    intptr_t resvd2;
} VstMidiSysexEvent;

typedef struct VstEvents {
    int32_t   numEvents;
    intptr_t  reserved;  /* must be zero */
    VstEvent *events[2]; /* actually numEvents entries */
} VstEvents;

/* transport/tempo info, returned from audioMasterGetTime */
typedef struct VstTimeInfo {
    double  samplePos;
    double  sampleRate;
    double  nanoSeconds;
    double  ppqPos;
    double  tempo;
    double  barStartPos;
    double  cycleStartPos;
    double  cycleEndPos;
    int32_t timeSigNumerator;
    int32_t timeSigDenominator;
    int32_t smpteOffset;
    int32_t smpteFrameRate;
    int32_t samplesToNextClock;
    int32_t flags;
} VstTimeInfo;

/* VstTimeInfo::flags */
#define kVstTransportChanged      (1 << 0)
#define kVstTransportPlaying      (1 << 1)
#define kVstTransportCycleActive  (1 << 2)
#define kVstTransportRecording    (1 << 3)
#define kVstAutomationWriting     (1 << 6)
#define kVstAutomationReading     (1 << 7)
#define kVstNanosValid            (1 << 8)
#define kVstPpqPosValid           (1 << 9)
#define kVstTempoValid            (1 << 10)
#define kVstBarsValid             (1 << 11)
#define kVstCyclePosValid         (1 << 12)
#define kVstTimeSigValid          (1 << 13)
#define kVstSmpteValid            (1 << 14)
#define kVstClockValid            (1 << 15)

/* pin (channel) description, from effGetInput/OutputProperties */
typedef struct VstPinProperties {
    char    label[64];
    int32_t flags;
    int32_t arrangementType;
    char    shortLabel[8];
    char    future[48];
} VstPinProperties;

#define kVstPinIsActive   (1 << 0)
#define kVstPinIsStereo   (1 << 1)
#define kVstPinUseSpeaker (1 << 2)

/* effGetPlugCategory */
enum {
    kPlugCategUnknown = 0,
    kPlugCategEffect,
    kPlugCategSynth,
    kPlugCategAnalysis,
    kPlugCategMastering,
    kPlugCategSpacializer,
    kPlugCategRoomFx,
    kPlugSurroundFx,
    kPlugCategRestoration,
    kPlugCategOfflineProcess,
    kPlugCategShell,
    kPlugCategGenerator
};

/* string length limits the SDK documents; hosts should still pass bigger
 * buffers, because plugins overrun these in practice. */
#define kVstMaxProgNameLen    24
#define kVstMaxParamStrLen     8
#define kVstMaxVendorStrLen   64
#define kVstMaxProductStrLen  64
#define kVstMaxEffectNameLen  32

typedef AEffect *(*VSTPluginMainProc)(audioMasterCallback audioMaster);

#ifdef __cplusplus
}
#endif
#endif /* VST2_H */
