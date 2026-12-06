/* The VariPhrase encoder (a port of V-Producer's VpEnc.dll), x86-64. */
#ifndef VPENC_H
#define VPENC_H
struct vpenc_job {
    /* in */
    const short *pcm;            /* 16-bit, 44.1 kHz, interleaved when stereo */
    unsigned frames;
    int channels;                /* 1 or 2 */
    int type;                    /* 1 SOLO, 3 BACKING, 5 ENSEMBLE */
    int key;                     /* original key, 60 = C4 */
    int tempo;                   /* BPM x 10000 */
    int loop_start, loop_end;    /* frames; V-Producer: 0 and frames */
    void (*progress)(int percent, void *user);
    void *user;
    /* out: valid until the next vpenc_run or vpenc_release */
    int status;                  /* 1 = done */
    const int *events;           /* count, then positions */
    const void *chunk[9];        /* 0 vpfl, 1 vmdl, 2 vpsc, 3 vpno, 4 vplp, 5 vpdt, 6 -, 7 rdmd, 8 data (scratch) */
    unsigned chunk_size[9];
};
int vpenc_run(struct vpenc_job *job);    /* the encoder's status (1 = done), < 0 on failure */
void vpenc_release(void);                 /* frees the last run's memory */
#endif
