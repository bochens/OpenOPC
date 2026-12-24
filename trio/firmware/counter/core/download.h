/* Files with results, from the memory card to the radio. Commands:
 *
 *   files                   lists them: {"type":"file","name":"OPC00001.TXT","bytes":5120} for each, then "files_end"
 *   file OPC00001.TXT       sends one, in pieces: {"type":"piece","name":...,"at":0,"data":"..."}, then "file_end"
 *   file OPC00001.TXT 7680  the same from byte 7680 on, if a piece got lost
 *   file stop
 *
 * "data" is base64. Results have the right of way: a piece is sent only while
 * at least half of the radio's line is free. */
#ifndef TRIO_DOWNLOAD_H
#define TRIO_DOWNLOAD_H
#include <stdbool.h>

void download_init(void);
/* True if the line is one of these commands. Only takes note of it, so it may
 * be called while the card is in use. */
bool download_ask(const char *line);
void download_stop(void);
/* In the main loop, never while the card is in use */
void download_poll(void);
#endif
