/* Audio out without interrupts: DMA channel 1 to the audio chip, restarted by polling.
 * Register order and values: VariOS-8 audio_dma_init 0x8C1B56D0, audio_dma_out_restart, DMTE1 handler
 * 0x8C1B52C0 (docs/bare/audio.md). */
#include "hw.h"
#include "audio.h"
#include "sine.h"

#define WORD0      0x142C03FFu
#define DMA_ENABLE 0x40000000u          /* word 0 bit 30: audio chip requests output data */
#define CHCR_AUDIO 0x00095044u
#define CHCR_DE    1u
#define CHCR_TE    2u
#define UNITS      32u                  /* 32-byte units per block */
#define GAIN_MAX   256

#define NBUF 4                           /* interrupt mode: blocks in the ring (polled mode uses two) */
static int32_t buffer[NBUF][BLOCK_FRAMES * SLOTS] __attribute__((section(".noinit"), aligned(32)));
static int32_t silence[BLOCK_FRAMES * SLOTS] __attribute__((section(".noinit"), aligned(32)));
static volatile unsigned head, tail;     /* interrupt mode: blocks filled / blocks handed to the DMA, both counting up */
static int irq_mode;
volatile unsigned audio_underruns;       /* interrupt mode: blocks of silence played because the next one was not ready */
static int playing;                     /* buffer the DMA is reading */
static int want_slots, want_on, slots, gain;
static unsigned phase;

/* The buffers are only touched through the uncached address, so no cache flushing is needed. */
static volatile int32_t *uncached(int i)
{
#ifdef HOST_TEST
    return buffer[i];
#else
    return (volatile int32_t *)((uint32_t)buffer[i] | 0x20000000u);
#endif
}

void (*audio_render)(volatile int32_t *block);     /* when set, it fills each block (32 frames x 8 slots) instead of the test tone */

static void fill_block(volatile int32_t *p)
{
    if (audio_render) {
        audio_render(p);
        return;
    }
    for (int f = 0; f < BLOCK_FRAMES; f++) {
        if (gain == 0)
            slots = want_slots;         /* change slots only while silent */
        int target = want_on && slots == want_slots ? GAIN_MAX : 0;
        gain += (gain < target) - (gain > target);
        int32_t v = (sine[phase] >> 8) * gain;
        phase = phase + 1 == 100 ? 0 : phase + 1;
        for (int s = 0; s < SLOTS; s++)
            *p++ = slots >> s & 1 ? v : 0;
    }
}

static void fill(int i) { fill_block(uncached(i)); }

static void fill_ring(void)
{
    fill_block(uncached(head & (NBUF - 1)));
    head++;
}

static void dma_set(int i)
{
    w32(SAR1, (uint32_t)(uintptr_t)uncached(i));
    w32(DAR1, AUDIO_OUT);
    w32(DMATCR1, UNITS);
}

void audio_defaults(void)
{
    w32(AUDIO_CTL0, WORD0);
    w32(AUDIO_CTL1, 0);
}

/* OS 1.07 clears the bit 150 ms into its start (0x8C052DC0); its factory test sets and clears it
 * (0x8C0945F0 / 0x8C094630). VariOS-8 clears it too (0x8C1D6130). */
void audio_mute(int on)
{
    w16(PDTRA, (uint16_t)((r16(PDTRA) & ~PIN_MUTE) | (on ? PIN_MUTE : 0)));
}

void audio_tone(int new_slots, int on)
{
    want_slots = new_slots;
    want_on = on;
}

void audio_open(void)
{
    for (int i = 0; i < 2; i++)
        for (int n = 0; n < BLOCK_FRAMES * SLOTS; n++)
            uncached(i)[n] = 0;
    playing = 0;
    want_slots = want_on = slots = gain = 0;
    phase = 0;

    audio_defaults();
    w32(CHCR(0), CHCR_AUDIO);
    w32(CHCR(1), CHCR_AUDIO);
    w32(CHCR(0), r32(CHCR(0)) & ~CHCR_DE);
    w32(CHCR(1), r32(CHCR(1)) & ~CHCR_DE);
    dma_set(0);
    w32(CHCR(1), r32(CHCR(1)) & ~CHCR_TE);
    w32(CHCR(1), r32(CHCR(1)) | CHCR_DE);
    w32(AUDIO_CTL0, WORD0 | DMA_ENABLE);
}

/* Interrupt mode. The restart is what Roland's handler does at each end of a block (0x8C1B52C0 -> audio_dma_out_restart 0x8C1B5760: chip request
 * off, SAR1, DAR1, DMATCR1 = 32, TE clear, request on); it runs from the DMAC interrupt, so a slow main loop can no longer make the DMA wait.
 * Roland renders in a task that runs at once after the interrupt; here the main loop renders into a ring of blocks ahead of the DMA. */
void audio_open_irq(void)
{
    for (int i = 0; i < NBUF; i++)
        for (int n = 0; n < BLOCK_FRAMES * SLOTS; n++)
            uncached(i)[n] = 0;
    for (int n = 0; n < BLOCK_FRAMES * SLOTS; n++)
        ((volatile int32_t *)((uint32_t)silence | 0x20000000u))[n] = 0;
    audio_defaults();
    w32(CHCR(0), CHCR_AUDIO);
    w32(CHCR(1), CHCR_AUDIO);
    w32(CHCR(0), r32(CHCR(0)) & ~CHCR_DE);
    w32(CHCR(1), r32(CHCR(1)) & ~CHCR_DE);
    head = tail = 0;
    audio_underruns = 0;
    irq_mode = 1;
    while (head - tail < 3)              /* the first blocks are ready before the DMA starts */
        fill_ring();
    w32(SAR1, (uint32_t)(uintptr_t)uncached(0));
    w32(DAR1, AUDIO_OUT);
    w32(DMATCR1, UNITS);
    tail = 1;                            /* block 0 is the one playing */
    w32(CHCR(1), r32(CHCR(1)) & ~CHCR_TE);
    w32(CHCR(1), r32(CHCR(1)) | CHCR_DE);
    w32(AUDIO_CTL0, WORD0 | DMA_ENABLE);
}

void audio_isr(void)
{
    if (!(r32(CHCR(1)) & CHCR_TE))
        return;
    w32(AUDIO_CTL0, WORD0);
    if (head != tail) {
        w32(SAR1, (uint32_t)(uintptr_t)uncached(tail & (NBUF - 1)));
        tail++;
    } else {
        w32(SAR1, (uint32_t)(uintptr_t)silence | 0x20000000u);
        audio_underruns++;
    }
    w32(DAR1, AUDIO_OUT);
    w32(DMATCR1, UNITS);
    w32(CHCR(1), r32(CHCR(1)) & ~CHCR_TE);
    w32(AUDIO_CTL0, WORD0 | DMA_ENABLE);
}

int audio_poll(void)
{
    if (irq_mode) {
        int n = 0;
        while (head - tail < 3) {        /* up to 3 blocks queued (2.2 ms) besides the one playing */
            fill_ring();
            n++;
        }
        return n;
    }
    if (!(r32(CHCR(1)) & CHCR_TE))
        return 0;
    w32(AUDIO_CTL0, WORD0);
    playing ^= 1;                       /* the other buffer is already filled */
    dma_set(playing);
    w32(CHCR(1), r32(CHCR(1)) & ~CHCR_TE);
    w32(AUDIO_CTL0, WORD0 | DMA_ENABLE);
    fill(playing ^ 1);                  /* the one that has just been played */
    return 1;
}
