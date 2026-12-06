/* File service protocol: the PC manages the unit's drives over USB MIDI (sdk/files.c on the unit, gui/ on the PC).
 * SysEx on port "VariOS MIDI". One reply per request; the PC sends the next request after the reply.
 *
 *   request  F0 7D 46 cmd seq payload F7        7D = non-commercial ID, 46 = 'F'
 *   reply    F0 7D 46 (cmd | 0x40) seq status payload F7
 *
 * status: VSF_OK or an error (VSF_E_*). Numbers: u14 = 2 bytes, u35 = 5 bytes of 7 bits, least significant first.
 * str = ASCII ended by a 0 byte. data = 7-in-8 packing (per group of up to 7 bytes: one byte with their top bits,
 * bit i = byte i, then the 7 low parts). Paths are the firmware's: "B:\SF2\Piano.sf2", folders end with "\".
 *
 *   cmd      request payload                    reply payload (after status)
 *   HELLO    -                                  version, max read u14, max write u14, features
 *   LIST     first u14, folder str              total u14, first u14, count,
 *                                               count x (flags, size u35, name str)        flags: VSF_DIR
 *            (first = 0 reads the folder again; count may be smaller than what is left)
 *   HASH     path str [, mode]                  size u35, 32 bytes SHA-256 as data         (reads the whole file
 *                                               on the unit: about 1 MB/s from a card)
 *            mode 1 = sample: SHA-256 of the size (4 bytes, LSB first), then the first and last VSF_SAMPLE bytes
 *            (the whole file when it is at most 2 x VSF_SAMPLE): a quick check that a file is the one recorded
 *   OPEN     mode, path str                     handle, size u35        mode: 0 read, 1 create (replaces)
 *   READ     handle, offset u35, count u14      offset u35, data
 *   WRITE    handle, offset u35, data           count u14 written (offset must follow the last write)
 *   CLOSE    handle                             -
 *   DELETE   path str                           -
 *   MKDIR    path str                           -          one folder, no trailing "\"; its parent must exist
 *   RMDIR    path str                           -          an empty folder
 *   LCD      -                                  2 x 16 characters: what the unit's LCD shows (& 0x7F)
 *   INTERNAL on                                 -          1: allow writing drive A: until 0 or the next boot
 *
 * Drive A: (the unit's internal flash) is read-only unless INTERNAL 1 was sent since the unit started: OPEN for
 * create, DELETE, MKDIR and RMDIR there answer VSF_E_READONLY.
 * Proxy 4 (the bare framework) has the card only: paths on A: answer VSF_E_NOTFOUND, INTERNAL VSF_E_UNSUPPORTED.
 * While a request runs the next one is answered VSF_E_BUSY.
 *
 * Fast transport (PROXY 3, sdk/usbdev.c with USB_FILES; PROXY 4: bare/usbfiles.c): the same messages on the unit's own USB device 1209:0001,
 * vendor interface (class FF), bulk EP 0x04 OUT / 0x85 IN. F0 and F7 frame each message; other bytes between
 * messages are padding. HELLO then reports VSF_USB_MAX as max read and max write. */
#ifndef VA_FILES_PROTO_H
#define VA_FILES_PROTO_H

#define VSF_ID0         0x7D
#define VSF_ID1         0x46
#define VSF_VERSION     2
#define VSF_REPLY       0x40
#define VSF_MAX_READ    840         /* bytes of file data per READ reply (the unit cuts any reply at 1024 bytes: 896 data bytes were already lost) */
#define VSF_MAX_WRITE   384         /* bytes of file data per WRITE request: 512 (597-byte SysEx) is lost on the way in */
#define VSF_MAX_REQUEST (16 + VSF_MAX_WRITE * 8 / 7 + 8 + 300)
#define VSF_MAX_REPLY   1000        /* a whole reply, F0..F7: the unit sends 1024 bytes at most and drops the end of a longer one */
#define VSF_USB_MAX     8192        /* bytes of file data per READ or WRITE on the USB bulk transport */
#define VSF_HANDLES     4
#define VSF_SAMPLE      65536       /* HASH mode 1 */
#define VSF_DIR         1           /* LIST flags */
#define VSF_F_MKDIR     1           /* HELLO features */

enum { VSF_HELLO = 1, VSF_LIST, VSF_HASH, VSF_OPEN, VSF_READ, VSF_WRITE, VSF_CLOSE, VSF_DELETE, VSF_MKDIR, VSF_RMDIR, VSF_LCD, VSF_INTERNAL };
enum { VSF_OK, VSF_E_BAD, VSF_E_BUSY, VSF_E_NOTFOUND, VSF_E_IO, VSF_E_READONLY, VSF_E_HANDLE, VSF_E_NOMEM,
       VSF_E_UNSUPPORTED, VSF_E_EXISTS, VSF_E_NOTEMPTY };

#endif
