/* al_host_kos.h: host stand-ins for the KOS calls the Audio Lab core makes.
 *
 * KOS does not build for the host, so the host checks (built with -DAL_HOST) get these
 * declarations instead: file, sound memory and channel calls for al_pool.c, the command layout
 * in the shape of KOS dc/sound/aica_comm.h, and a non-blocking semaphore for al_mbox.c. Maths is
 * the real SH4ZAM, never faked. Says nothing about the chip.
 *
 * Use: include through the core sources under -DAL_HOST; each host check defines the functions
 * it needs.
 */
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

typedef struct {
    uint8_t cmd;
    uint8_t size;
    uint8_t pad[2];
    uint32_t cmd_id;
    uint32_t timestamp;
    uint8_t cmd_data[];
} aica_cmd_t;
typedef struct {
    uint32_t cmd;
    uint32_t base;
    uint32_t type;
    uint32_t length;
    uint32_t loop;
    uint32_t loopstart;
    uint32_t loopend;
    uint32_t freq;
    uint32_t vol;
    uint32_t pan;
    uint32_t pos;
    uint32_t pad[5];
} aica_channel_t;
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

/* KOS semaphore stand-in for al_mbox.c: a counter, no blocking (the host checks never wait). */
typedef struct {
    int initialized;
    volatile int count;
} semaphore_t;
#define SEM_INITIALIZER(value) { 1, value }

/* Adds one to s. Returns 0. */
static inline int sem_signal(semaphore_t *s) {
    s->count = s->count + 1;
    return 0;
}

/* Takes one from s if it has one. Returns 0, or -1 when s is empty. */
static inline int sem_trywait(semaphore_t *s) {
    if (s->count <= 0) {
        return -1;
    }
    s->count = s->count - 1;
    return 0;
}

/* As sem_trywait: the host never blocks. */
static inline int sem_wait(semaphore_t *s) {
    return sem_trywait(s);
}

/* As sem_trywait; ms is ignored. */
static inline int sem_wait_timed(semaphore_t *s, unsigned ms) {
    (void)ms;
    return sem_trywait(s);
}

/* Does nothing on the host. */
static inline void thd_pass(void) {
}

#endif
