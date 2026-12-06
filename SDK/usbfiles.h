#ifndef BARE_USBFILES_H
#define BARE_USBFILES_H
#include <stdint.h>

/* The file service (sdk/files.c, protocol sdk/files_proto.h) on the M66291 (area 1, 0xA4000000), the unit's second
 * USB function controller: device 1209:0001 "VariOS Proxy", one vendor interface (class FF) with bulk EP 0x04 OUT
 * (requests) and EP 0x85 IN (replies), 8 KB of file data per request. USB MIDI stays on the M38K2 (usbmidi.c).
 * Polled from instrument_render, once per block; the chip's interrupt (IRL0) stays off (irq.c). Ported from the
 * OS 1.07 driver sdk/usbdev.c (USB_FILES part, PROXY 3, which ran on the unit); the PC side is gui/lib/vs_usb.c.
 *
 * Use: instrument_init -> usbf_takeover(); every block usbf_poll() (it connects the chip after about 15 ms);
 * va_service -> usbf_service() (runs a received request: the card is read and written in task context only). */

struct usbf_state {                /* fixed order: tools read it as words */
    uint32_t requests;             /* control requests handled */
    uint32_t stalls;               /* requests answered with STALL */
    uint32_t resets;               /* bus resets seen */
    uint32_t log_pos;              /* next log slot */
    uint32_t log[16][2];           /* type|request<<8|value<<16, index|length<<16 */
    uint32_t f_requests;           /* file requests received on EP4 */
    uint32_t f_dropped;            /* requests too long for the buffer */
    uint32_t f_rx_bytes;           /* bytes read from EP4 */
    uint32_t f_tx_bytes;           /* bytes written to EP5 */
};
extern struct usbf_state usbf_state;

enum { USBF_OFF, USBF_WAIT, USBF_ENUM, USBF_READY, USBF_SUSPENDED };

void usbf_takeover(void);          /* disconnects the chip (pull-up off, SIE in reset) */
void usbf_poll(void);              /* once per block: connect, control requests, request and reply bytes */
void usbf_service(void);           /* task context: run the request received, if any */
int  usbf_bus(void);               /* USBF_*: how far the host has come */

#endif
