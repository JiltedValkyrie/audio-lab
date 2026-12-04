/* Host stand-ins for the KOS calls src/core/al_pool.c makes (KOS does not build for the host; maths is the real SH4ZAM, never faked), for tools/al_pool_check.c only (built with -DAL_HOST). Says nothing about the chip.
 * Command layout copied in shape from KOS dc/sound/aica_comm.h (aica_cmd_t, aica_channel_t, AICA_CMDSTR_CHANNEL); the values the check needs are the ones al_pool.c sets. */
#ifndef AL_HOST_KOS_H
#define AL_HOST_KOS_H

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/types.h>

typedef int file_t;
#define O_RDONLY 0
file_t fs_open(const char *path, int mode);
size_t fs_total(file_t f);
ssize_t fs_read(file_t f, void *buf, size_t n);
int fs_close(file_t f);
void *memalign(size_t align, size_t n);

int snd_sfx_chn_alloc(void);
uint32_t snd_mem_malloc(size_t n);
void snd_mem_free(uint32_t at);
void spu_memload(uint32_t at, void *src, size_t n);
void thd_sleep(int ms);

typedef struct { uint8_t cmd, size, pad[2]; uint32_t cmd_id, timestamp; uint8_t cmd_data[]; } aica_cmd_t;
typedef struct { uint32_t cmd, base, type, length, loop, loopstart, loopend, freq, vol, pan, pos, pad[5]; } aica_channel_t;
#define AICA_CMDSTR_CHANNEL(T, CMDR, CHANR) \
    uint32_t T[(sizeof(aica_cmd_t) + sizeof(aica_channel_t)) / 4]; \
    aica_cmd_t *CMDR = (aica_cmd_t *)T; \
    aica_channel_t *CHANR = (aica_channel_t *)(CMDR->cmd_data);
#define AICA_CMDSTR_CHANNEL_SIZE ((sizeof(aica_cmd_t) + sizeof(aica_channel_t)) / 4)
#define AICA_CMD_CHAN       0x00000002
#define AICA_CH_CMD_START   0x00000001
#define AICA_CH_START_DELAY 0x00100000
#define AICA_SM_16BIT       0
int snd_sh4_to_aica(void *packet, uint32_t size);

/* KOS semaphore stand-in for src/core/al_mbox.c: a counter, no blocking (the host checks never wait) */
typedef struct { int initialized; volatile int count; } semaphore_t;
#define SEM_INITIALIZER(value) { 1, value }
static inline int sem_signal(semaphore_t *s) { s->count = s->count + 1; return 0; }
static inline int sem_trywait(semaphore_t *s) { if (s->count <= 0) { return -1; } s->count = s->count - 1; return 0; }
static inline int sem_wait(semaphore_t *s) { return sem_trywait(s); }
static inline int sem_wait_timed(semaphore_t *s, unsigned ms) { (void)ms; return sem_trywait(s); }
static inline void thd_pass(void) { }


#endif
