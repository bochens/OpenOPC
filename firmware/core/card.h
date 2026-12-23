/* Keeps results and events on the memory card. Each power-up starts a new
 * file: OPC00001.TXT, OPC00002.TXT and so on. The lines are the same as those
 * sent to a computer. */
#ifndef OPC_CARD_H
#define OPC_CARD_H
#include <stdbool.h>

typedef enum {
    CARD_NONE,      /* none, or not readable. Looked for every 10 s */
    CARD_READY,
    CARD_FAULT,     /* it stopped working. Tried again in 10 s */
    CARD_FULL,      /* until the next power-up */
} card_state_t;

void card_init(void);
/* Take text for the card, whole lines only. False if there is no room or no
 * card. */
bool card_queue(const char *text, int len);
/* Call from the main loop. Calls card_wait while the card is busy: a few
 * seconds in all when a slow card has many blocks to write. */
void card_poll(void);
/* true: write only once in 10 s, all that has come in since. Sooner only if the
 * 8 KB kept for it are nearly full. */
void card_spare(bool on);
/* Write everything now: the supply is failing. */
void card_flush(void);
card_state_t card_state(void);
const char *card_state_text(card_state_t s);
int card_file_number(void);
#endif
