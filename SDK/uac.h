#ifndef BARE_UAC_H
#define BARE_UAC_H
#include <stdint.h>

/* USB Audio Class 1.0 on the M66291 (area 1, 0xA4000000), the unit's second USB function controller (USB MIDI stays on
 * the M38K2, usbmidi.c). 44.1 kHz, 2 channels, 16 bit: playback (EP1 iso OUT, asynchronous, feedback EP 0x82) and
 * capture (EP3 iso IN). Device 1209:0001 "VariOS Audio". Polled from instrument_render, once per block; the chip's
 * interrupt (IRL0) stays off (irq.c). Ported from the OS 1.07 driver sdk/usbdev.c (audio part); findings in
 * docs/bare/usbaudio.md.
 *
 * Use: instrument_init -> uac_takeover(); then every block uac_poll() (it connects the chip after about 15 ms),
 * uac_capture(bus) for what the PC records, uac_read() for what the PC plays. */

struct uac_state {                 /* fixed order: tools read it as words */
    uint32_t requests;             /* control requests handled */
    uint32_t stalls;               /* requests answered with STALL */
    uint32_t resets;               /* bus resets seen */
    uint32_t alt;                  /* IF1 (playback) alternate setting */
    uint32_t rate;                 /* last SET_CUR sampling frequency */
    uint32_t log_pos;              /* next log slot */
    uint32_t log[16][2];           /* type|request<<8|value<<16, index|length<<16 */
    /* playback */
    uint32_t packets;              /* EP1 packets read */
    uint32_t overruns;             /* frames dropped: ring full */
    uint32_t underruns;            /* ring ran empty while playing */
    uint32_t fill;                 /* frames in the ring */
    uint32_t feedback;             /* last feedback value, 10.14 frames per ms */
    uint32_t playing;
    /* capture */
    uint32_t alt_in;               /* IF2 alternate setting */
    uint32_t in_packets;           /* EP3 packets written */
    uint32_t in_overruns;          /* frames dropped: capture ring full */
    uint32_t in_short;             /* packets sent with fewer than 44 frames */
    uint32_t in_fill;              /* frames in the capture ring */
};
extern struct uac_state uac_state;

enum { UAC_OFF, UAC_WAIT, UAC_ENUM, UAC_READY, UAC_SUSPENDED };

void uac_takeover(void);           /* disconnects the chip (pull-up off, SIE in reset) */
void uac_poll(void);               /* once per block: connect, control requests, the streams */
int  uac_bus(void);                /* UAC_*: how far the host has come */
/* the next 32 frames the PC plays, -1..1 (int16 full scale = 1); 0 = nothing (not playing), the arrays untouched */
int  uac_read(float left[32], float right[32]);
/* 32 frames for the PC to record, bus scale (2^31 = 0 dBFS) */
void uac_capture(const float *left, const float *right, int stride);

#endif
