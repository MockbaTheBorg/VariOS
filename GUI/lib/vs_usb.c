#include <stdlib.h>
#include <string.h>
#include <glib.h>
#include <libusb.h>
#include "vs_usb.h"

#define VID      0x1209
#define PID      0x0001
#define EP_OUT   0x04
#define EP_IN    0x85
#define MSG_MAX  (64 * 1024)

struct vs_usb {
    libusb_context *ctx;
    libusb_device_handle *h;
    int iface;
    void (*on_msg)(void *user, const uint8_t *m, int n);
    void *user;
    GThread *reader;
    volatile gint stop;
    uint8_t *msg;
    int len, in_msg;
};

/* bytes from EP 0x85: F0 starts a message, F7 ends it, anything else outside a message is padding */
static void take(struct vs_usb *u, const uint8_t *p, int n)
{
    for (int i = 0; i < n; i++) {
        uint8_t b = p[i];
        if (b == 0xF0) { u->in_msg = 1; u->len = 0; }
        if (!u->in_msg) continue;
        if (u->len < MSG_MAX) u->msg[u->len++] = b;
        else { u->in_msg = 0; continue; }
        if (b == 0xF7) { u->in_msg = 0; u->on_msg(u->user, u->msg, u->len); }
    }
}

static gpointer reader(gpointer data)
{
    struct vs_usb *u = data;
    static __thread uint8_t buf[16384];
    while (!g_atomic_int_get(&u->stop)) {
        int got = 0;
        int r = libusb_bulk_transfer(u->h, EP_IN, buf, sizeof buf, &got, 100);
        if (got > 0) take(u, buf, got);
        if (r == LIBUSB_ERROR_NO_DEVICE || r == LIBUSB_ERROR_IO) break;
        if (r == LIBUSB_ERROR_PIPE) libusb_clear_halt(u->h, EP_IN);
    }
    return NULL;
}

/* the vendor-class interface of the configuration: 0 (PROXY) or 3 (USBAUDIO) */
static int find_iface(libusb_device *dev)
{
    struct libusb_config_descriptor *c;
    if (libusb_get_active_config_descriptor(dev, &c)) return -1;
    int found = -1;
    for (int i = 0; i < c->bNumInterfaces && found < 0; i++)
        for (int a = 0; a < c->interface[i].num_altsetting; a++)
            if (c->interface[i].altsetting[a].bInterfaceClass == 0xFF) found = c->interface[i].altsetting[a].bInterfaceNumber;
    libusb_free_config_descriptor(c);
    return found;
}

struct vs_usb *vs_usb_open(void (*on_msg)(void *user, const uint8_t *m, int n), void *user, const char **why)
{
    const char *dummy;
    if (!why) why = &dummy;
    struct vs_usb *u = g_new0(struct vs_usb, 1);
    u->on_msg = on_msg;
    u->user = user;
    u->iface = -1;
    if (libusb_init(&u->ctx)) { *why = "libusb cannot start"; g_free(u); return NULL; }
    u->h = libusb_open_device_with_vid_pid(u->ctx, VID, PID);
    if (!u->h) {
        *why = "no VariOS USB device (PROXY 3 not running), or no access to it (udev rule gui/99-varios.rules)";
        goto fail;
    }
    u->iface = find_iface(libusb_get_device(u->h));
    if (u->iface < 0) { *why = "the unit's USB device has no file interface (old program)"; goto fail; }
    if (libusb_claim_interface(u->h, u->iface)) { *why = "the file interface is in use by another program"; u->iface = -1; goto fail; }
    u->msg = g_malloc(MSG_MAX);
    u->reader = g_thread_new("vs_usb", reader, u);
    return u;
fail:
    vs_usb_close(u);
    return NULL;
}

int vs_usb_send(struct vs_usb *u, const uint8_t *m, int n)
{
    uint8_t *b = (uint8_t *)m;
    int len = n;
    if (n % 64 == 0) {                  /* the unit needs a short packet to see the end */
        b = g_malloc((gsize)n + 1);
        memcpy(b, m, (size_t)n);
        b[len++] = 0;
    }
    int sent = 0, r = libusb_bulk_transfer(u->h, EP_OUT, b, len, &sent, 3000);
    if (b != m) g_free(b);
    return r || sent != len ? -1 : 0;
}

void vs_usb_close(struct vs_usb *u)
{
    if (!u) return;
    if (u->reader) {
        g_atomic_int_set(&u->stop, 1);
        g_thread_join(u->reader);
    }
    if (u->iface >= 0) libusb_release_interface(u->h, u->iface);
    if (u->h) libusb_close(u->h);
    if (u->ctx) libusb_exit(u->ctx);
    g_free(u->msg);
    g_free(u);
}
