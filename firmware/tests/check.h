#ifndef CHECK_H
#define CHECK_H
#include <stdio.h>
#include <stdlib.h>
extern int checks_failed;
#define CHECK(cond, ...) do { if (!(cond)) { checks_failed++; \
    printf("FAIL %s:%d: %s: ", __FILE__, __LINE__, #cond); \
    printf(__VA_ARGS__); printf("\n"); } } while (0)
#define CHECK_NEAR(a, b, tol) CHECK(fabs((double)(a) - (double)(b)) <= (tol), \
    "got %g, expected %g +- %g", (double)(a), (double)(b), (double)(tol))
#define CHECKS_DONE() (printf(checks_failed ? "%d checks failed\n" : "all passed\n", \
    checks_failed), checks_failed != 0)
#endif
