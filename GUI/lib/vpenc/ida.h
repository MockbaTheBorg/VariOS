/* what Hex-Rays output needs, in C (gnu11), for a 32-bit build */
#ifndef IDA_H
#define IDA_H
typedef unsigned char _BYTE;
typedef unsigned short _WORD;
typedef unsigned int _DWORD;
typedef unsigned long long _QWORD;
typedef char _UNKNOWN;
typedef signed char __int8;
typedef short __int16;
typedef long long __int64;
typedef int BOOL;
typedef _Bool bool;
#ifdef __x86_64__
typedef unsigned long size_t;
typedef unsigned long uintptr_t;
void *vp_lowfn(void *);                     /* a code address below 2 GB (a thunk) for one of our functions */
#define LOWFN(f) vp_lowfn((void *)(f))
#else
typedef unsigned int size_t;
typedef unsigned int uintptr_t;
#define LOWFN(f) (f)
#endif
#define true 1
#define false 0
#define nullptr 0
#define __cdecl __attribute__((cdecl))
#define BYTEn(x, n) (*((_BYTE *)&(x) + (n)))
#define WORDn(x, n) (*((_WORD *)&(x) + (n)))
#define DWORDn(x, n) (*((_DWORD *)&(x) + (n)))
#define SBYTEn(x, n) (*((signed char *)&(x) + (n)))
#define SWORDn(x, n) (*((short *)&(x) + (n)))
#define SDWORDn(x, n) (*((int *)&(x) + (n)))
#define LOBYTE(x) BYTEn(x, 0)
#define HIBYTE(x) BYTEn(x, sizeof(x) - 1)
#define BYTE1(x) BYTEn(x, 1)
#define BYTE2(x) BYTEn(x, 2)
#define BYTE3(x) BYTEn(x, 3)
#define LOWORD(x) WORDn(x, 0)
#define HIWORD(x) WORDn(x, sizeof(x) / 2 - 1)
#define LODWORD(x) DWORDn(x, 0)
#define HIDWORD(x) DWORDn(x, sizeof(x) / 4 - 1)
#define SLOBYTE(x) SBYTEn(x, 0)
#define SHIBYTE(x) SBYTEn(x, sizeof(x) - 1)
#define SBYTE1(x) SBYTEn(x, 1)
#define SBYTE2(x) SBYTEn(x, 2)
#define SLOWORD(x) SWORDn(x, 0)
#define SHIWORD(x) SWORDn(x, sizeof(x) / 2 - 1)
#define SLODWORD(x) SDWORDn(x, 0)
#define SHIDWORD(x) SDWORDn(x, sizeof(x) / 4 - 1)
#define __PAIR64__(high, low) (((_QWORD)(_DWORD)(high) << 32) | (_DWORD)(low))
#define COERCE_DOUBLE(v) ({ union { _QWORD q; double d; } u_ = { .q = (_QWORD)(v) }; u_.d; })
#define COERCE_UNSIGNED_INT64(v) ({ union { _QWORD q; double d; } u_ = { .d = (v) }; u_.q; })
#define abs32(x) ((x) < 0 ? -(x) : (x))
void *memset(void *, int, size_t);
void *memcpy(void *, const void *, size_t);
#define qmemcpy memcpy
double sqrt(double);
double atan2(double, double);
#endif
