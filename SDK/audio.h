#ifndef BARE_AUDIO_H
#define BARE_AUDIO_H
#include <stdint.h>

#define BLOCK_FRAMES 32
#define SLOTS        8

void audio_defaults(void);              /* audio chip control words, as VariOS-8 writes them at boot */
void audio_open(void);                  /* start DMA channel 1; output is silence until audio_tone */
void audio_open_irq(void);              /* like audio_open, but the DMA restarts from the DMAC interrupt (irq.c) and audio_poll only renders ahead */
void audio_mute(int on);                /* output mute; on after board_init */
int  audio_poll(void);                  /* call at least every few microseconds; 1 = a block was started */
extern void (*audio_render)(volatile int32_t *block);   /* set before audio_open: renders one block, 32 frames x 8 int32 slots, 2^31 = full scale */
void audio_tone(int slots, int on);     /* 441 Hz on the bus slots in the bit mask, faded in and out */

#endif
