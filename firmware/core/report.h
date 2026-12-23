/* Builds one line of JSON in a fixed buffer. */
#ifndef OPC_REPORT_H
#define OPC_REPORT_H
#include <stdbool.h>
#include <stdint.h>

#ifndef REPORT_MAX
#define REPORT_MAX 1800
#endif
typedef struct { char text[REPORT_MAX]; int len; bool full; } report_t;

void report_begin(report_t *r, const char *type);
void report_num(report_t *r, const char *name, double v, int decimals);
void report_text(report_t *r, const char *name, const char *v);
void report_bool(report_t *r, const char *name, bool v);
void report_list(report_t *r, const char *name, const float *v, int n, int decimals);
/* A list of words. Open it, add words, close it. */
void report_words(report_t *r, const char *name);
void report_word(report_t *r, const char *w);
void report_words_end(report_t *r);
bool report_send(report_t *r);

/* Writes 4 characters per 3 bytes, returns the length. */
int base64(char *out, const uint8_t *in, int n);
#endif
