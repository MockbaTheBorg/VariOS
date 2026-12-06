#ifndef BARE_USBMIDI_H
#define BARE_USBMIDI_H
#include <stdint.h>

/* USB MIDI through the M38K2 (0xB1000000-02, ready line PDTRA bit 11): a transcription of VariOS-8's driver, docs/bare/usb.md. */
void usbmidi_open(void);                            /* descriptors in, bus connected; the host enumerates by itself */
void usbmidi_poll(void);                            /* call often: serves the chip's requests, collects incoming packets */
int  usbmidi_connected(void);                       /* the host sent SET_CONFIGURATION */
int  usbmidi_get(uint8_t packet[4]);                /* 1 = a USB-MIDI event packet (cable << 4 | CIN, 3 bytes) arrived */
int  usbmidi_put(const uint8_t packet[4]);          /* 1 = sent; 0 = not connected */
int  usbmidi_put_many(const uint8_t *packets, unsigned count);   /* 1..16 packets in one transfer; 1 = sent */
const char *usbmidi_version(void);                  /* the chip's version string read at start-up (32 chars) */

void usbmidi_irq(int on);              /* 1: the IRL2 interrupt (irq.c, irq_enable first) wakes usbmidi_poll, which runs the transfers (Roland's USB task) */
#endif
