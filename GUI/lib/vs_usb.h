/* Fast transport for the file service: the unit's own USB device (1209:0001 "VariOS Proxy" / "VariOS Audio", PROXY 3
 * or USBAUDIO), vendor interface, bulk EP 0x04 OUT / 0x85 IN. Carries the same SysEx messages as USB MIDI
 * (sdk/files_proto.h), with VSF_USB_MAX bytes of file data per request. A reader thread hands each message from the
 * unit to on_msg. Needs read/write access to the device node (udev rule: gui/99-varios.rules). */
#ifndef VS_USB_H
#define VS_USB_H

#include <stdint.h>

struct vs_usb;

/* NULL when no such device is there or it cannot be opened (*why, if given, says which) */
struct vs_usb *vs_usb_open(void (*on_msg)(void *user, const uint8_t *m, int n), void *user, const char **why);
int vs_usb_send(struct vs_usb *u, const uint8_t *m, int n);   /* 0 = sent */
void vs_usb_close(struct vs_usb *u);

#endif
