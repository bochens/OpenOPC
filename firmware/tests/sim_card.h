/* A memory card, as its data sheet describes it, at the level of single bytes
 * on the wires. It holds 40 MB, formatted as FAT32. */
#ifndef SIM_CARD_H
#define SIM_CARD_H
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    /* set these at any time */
    bool there;
    bool old;            /* first generation: no command 8, addresses in bytes */
    int busy_ms;         /* how long each write takes */
    int bad_reads;       /* so many blocks arrive with a wrong bit */
    int bad_writes;      /* so many writes are refused */
    bool dead;           /* no longer answers */
    /* counts */
    int writes, reads, wrong_crc, too_fast;
} sim_card_t;
extern sim_card_t sim_card;

/* mbr: with a partition table, as cards are sold. free_clusters: 0 = all,
 * -1 = no format at all */
void sim_card_format(bool mbr, int free_clusters);
void sim_card_plug(void);        /* out and in again */
/* Reads file OPCnnnnn.TXT without FatFs. Returns its length, -1 if none. */
int sim_card_file(int number, char *to, int max);
void sim_card_save(const char *path);
#endif
