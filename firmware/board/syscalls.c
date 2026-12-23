/* The C library asks for these. Only memory for printf is real. */
#include <errno.h>
#include <stddef.h>
#include <sys/stat.h>

extern char end, _heap_end;

void *_sbrk(ptrdiff_t n)
{
    static char *top = &end;
    if (top + n > &_heap_end) {
        errno = ENOMEM;
        return (void *)-1;
    }
    char *was = top;
    top += n;
    return was;
}
int _write(int f, const char *p, int n) { (void)f; (void)p; return n; }
int _read(int f, char *p, int n) { (void)f; (void)p; (void)n; return 0; }
int _close(int f) { (void)f; return -1; }
int _lseek(int f, int o, int w) { (void)f; (void)o; (void)w; return 0; }
int _fstat(int f, struct stat *s) { (void)f; s->st_mode = S_IFCHR; return 0; }
int _isatty(int f) { (void)f; return 1; }
int _getpid(void) { return 1; }
int _kill(int p, int s) { (void)p; (void)s; return -1; }
void _exit(int c) { (void)c; for (;;) ; } /* the watchdog resets */
void _init(void) {}
void _fini(void) {}
