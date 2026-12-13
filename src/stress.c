/*
 * stress.c -- correctness test for the rate limiter's shared counter.
 *
 *   ./stress LOCK [THREADS=8] [ROUNDS=300] [SPIN_LIMIT=2000] [WINDOW=25]    LOCK = none | tas | cas | two | mutex
 *
 * "none" is the BROKEN version (no mutual exclusion). The other four are the fixed versions
 * ("mutex" is the pthread baseline).
 *
 * Test A  lost updates:   every thread does `counter++` ITERS times. Exact answer: THREADS*ITERS.
 * Test B  over-limit:     a customer has LIMIT requests per minute. Every request does
 *                         `if (admitted < LIMIT) admitted++, allow;` -- check-then-act.
 *                         Offered load is 8x the limit. Exact answer: admitted == LIMIT, never more.
 *                         Repeated for ROUNDS rounds with fresh threads each time.
 *
 * WINDOW is how much work the request handler does between the check and the update. It is a
 * knob, not a trick: the race exists at WINDOW=0 (try it), the window just sets how often it bites.
 *
 * Threads wait at a barrier before the hot loop. Without it, thread creation is slow enough that
 * each thread often finishes before the next one starts, nothing interleaves, and the broken
 * version looks correct.
 *
 * AI assistance: drafted and revised with Claude (Anthropic); built and run by the author.
 *   See README.md, "Credits and attribution".
 */
#define _GNU_SOURCE
#include "lock.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>

#define MAXT 64
#define ITERS 200000L        /* Test A: increments per thread */
#define LIMIT 1000           /* Test B: requests allowed per customer per minute */

static lock_t lk;
static pthread_barrier_t start_line;
static int nthreads;

/* volatile: stop the compiler turning the loop into one big add, so the race is in the
 * hardware's hands, not the optimizer's. (It is still a data race in C11 -- that is the point.) */
static volatile long counter;
static volatile long admitted;
static long requests_per_thread;
static long window;      /* work between the check and the update, in loop iterations */

static void bookkeeping(long n)
{
    volatile long x = 0;
    for (long i = 0; i < n; i++) x += i;
}

static void *worker_a(void *arg)
{
    (void)arg;
    pthread_barrier_wait(&start_line);
    for (long i = 0; i < ITERS; i++) {
        lock_acquire(&lk);
        counter++;
        lock_release(&lk);
    }
    return NULL;
}

static void *worker_b(void *arg)
{
    (void)arg;
    pthread_barrier_wait(&start_line);
    for (long i = 0; i < requests_per_thread; i++) {
        lock_acquire(&lk);
        if (admitted < LIMIT) {        /* check ...                                          */
            bookkeeping(window);       /* (a real gateway looks up the customer record here) */
            admitted = admitted + 1;   /* ... then act                                       */
        }
        lock_release(&lk);
    }
    return NULL;
}

static void run_threads(void *(*fn)(void *))
{
    pthread_t t[MAXT];
    pthread_barrier_init(&start_line, NULL, (unsigned)nthreads);
    for (int i = 0; i < nthreads; i++)
        if (pthread_create(&t[i], NULL, fn, NULL) != 0) { perror("pthread_create"); exit(2); }
    for (int i = 0; i < nthreads; i++)
        pthread_join(t[i], NULL);
    pthread_barrier_destroy(&start_line);
}

int main(int argc, char *argv[])
{
    lock_kind kind;
    if (argc < 2 || lock_parse(argv[1], &kind) != 0) {
        fprintf(stderr, "usage: %s none|tas|cas|two|mutex [threads=8] [rounds=300] [spin_limit=2000] [window=25]\n", argv[0]);
        return 2;
    }
    nthreads = argc > 2 ? atoi(argv[2]) : 8;
    int rounds = argc > 3 ? atoi(argv[3]) : 300;
    long spin = argc > 4 ? atol(argv[4]) : 2000;
    window = argc > 5 ? atol(argv[5]) : 25;
    if (nthreads < 1 || nthreads > MAXT || rounds < 1) { fprintf(stderr, "bad arguments\n"); return 2; }
    lock_init(&lk, kind, spin);

    printf("lock=%s threads=%d window=%ld\n", lock_name(kind), nthreads, window);

    /* ---- Test A ---- */
    counter = 0;
    run_threads(worker_a);
    long want = (long)nthreads * ITERS;
    int a_ok = (counter == want);
    printf("Test A (lost updates): expected %ld, got %ld, lost %ld  -> %s\n",
           want, (long)counter, want - (long)counter, a_ok ? "PASS" : "FAIL");

    /* ---- Test B ---- */
    requests_per_thread = (8L * LIMIT + nthreads - 1) / nthreads;     /* ~8x the limit offered */
    int bad_rounds = 0;
    long worst = 0;
    for (int r = 0; r < rounds; r++) {
        admitted = 0;
        run_threads(worker_b);
        if (admitted > LIMIT) {
            bad_rounds++;
            if (admitted - LIMIT > worst) worst = admitted - LIMIT;
        }
    }
    int b_ok = (bad_rounds == 0);
    printf("Test B (over-limit):   limit %d, %d of %d rounds admitted MORE than the limit "
           "(worst overshoot %ld)  -> %s\n", LIMIT, bad_rounds, rounds, worst, b_ok ? "PASS" : "FAIL");

    lock_destroy(&lk);
    return (a_ok && b_ok) ? 0 : 1;
}
