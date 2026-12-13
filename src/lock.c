/*
 * lock.c -- test&set, compare&swap and two-phase locks (C11 atomics + pthreads only).
 *
 * BUSY-WAITING JUSTIFICATION (project rule: no busy-wait without a written reason).
 *   The spin loops below are the thing this project measures: a spinlock is only ever
 *   acceptable when the critical section is much shorter than a context switch (a few
 *   hundred nanoseconds against several microseconds to sleep and wake) and the holder is
 *   running on another core. The two-phase lock bounds its spinning (spin_limit) and then
 *   sleeps, because spinning on a holder that is not running burns a whole core for nothing.
 *   cpu_relax() (the x86 PAUSE hint) is used inside every spin loop so a spinning hyperthread
 *   does not starve its sibling and the loop does not hammer the memory pipeline.
 *
 * AI assistance: drafted and revised with Claude (Anthropic); built and run by the author.
 *   See README.md, "Credits and attribution".
 */
#define _GNU_SOURCE
#include "lock.h"

#include <string.h>

static inline void cpu_relax(void)
{
#if defined(__x86_64__) || defined(__i386__)
    __builtin_ia32_pause();
#elif defined(__aarch64__)
    __asm__ __volatile__("yield");
#endif
}

void lock_init(lock_t *l, lock_kind kind, long spin_limit)
{
    l->kind = kind;
    l->spin_limit = spin_limit;
    atomic_flag_clear(&l->tas);
    atomic_init(&l->word, 0);
    atomic_init(&l->waiters, 0);
    pthread_mutex_init(&l->m, NULL);
    pthread_cond_init(&l->cv, NULL);
}

void lock_destroy(lock_t *l)
{
    pthread_mutex_destroy(&l->m);
    pthread_cond_destroy(&l->cv);
}

/* Try to move word 0 -> 1. Sequentially consistent on purpose: see lock_release(). */
static int try_take(lock_t *l)
{
    int expected = 0;
    return atomic_compare_exchange_strong(&l->word, &expected, 1);
}

void lock_acquire(lock_t *l)
{
    switch (l->kind) {
    case LK_NONE:
        return;                                   /* the broken version: no mutual exclusion */

    case LK_MUTEX:
        pthread_mutex_lock(&l->m);                /* baseline: glibc's futex-based mutex */
        return;

    case LK_TAS:
        /* test&set returns the OLD value: 1 means somebody else holds it, so keep trying. */
        while (atomic_flag_test_and_set_explicit(&l->tas, memory_order_acquire))
            cpu_relax();
        return;

    case LK_CAS:
        /* compare&swap: succeed only if the word is still 0, and write 1 in the same step. */
        for (;;) {
            int expected = 0;
            if (atomic_compare_exchange_weak_explicit(&l->word, &expected, 1,
                                                      memory_order_acquire, memory_order_relaxed))
                return;
            cpu_relax();
        }

    case LK_TWO:
        /* Phase 1: spin a bounded number of times (cheap look first, then the atomic). */
        for (long i = 0; i < l->spin_limit; i++) {
            if (atomic_load_explicit(&l->word, memory_order_relaxed) == 0 && try_take(l))
                return;
            cpu_relax();
        }
        /* Phase 2: sleep. waiters is raised under m BEFORE the last attempt, so a releaser
         * either sees waiters > 0 (and signals under m, after we are really waiting) or
         * we see word == 0 on our attempt. Either way no wakeup is lost. */
        pthread_mutex_lock(&l->m);
        atomic_fetch_add(&l->waiters, 1);
        while (!try_take(l))
            pthread_cond_wait(&l->cv, &l->m);
        atomic_fetch_sub(&l->waiters, 1);
        pthread_mutex_unlock(&l->m);
        return;
    }
}

void lock_release(lock_t *l)
{
    switch (l->kind) {
    case LK_NONE:
        return;
    case LK_MUTEX:
        pthread_mutex_unlock(&l->m);
        return;
    case LK_TAS:
        atomic_flag_clear_explicit(&l->tas, memory_order_release);
        return;
    case LK_CAS:
        atomic_store_explicit(&l->word, 0, memory_order_release);
        return;
    case LK_TWO:
        /* store-then-load of two different variables: needs seq_cst on both sides (here and in
         * try_take / the waiters increment) or the releaser could miss a waiter that is about
         * to sleep. */
        atomic_store(&l->word, 0);
        if (atomic_load(&l->waiters) > 0) {
            pthread_mutex_lock(&l->m);
            pthread_cond_signal(&l->cv);
            pthread_mutex_unlock(&l->m);
        }
        return;
    }
}

const char *lock_name(lock_kind k)
{
    switch (k) {
    case LK_NONE: return "none";
    case LK_TAS:  return "tas";
    case LK_CAS:  return "cas";
    case LK_TWO:  return "two";
    case LK_MUTEX: return "mutex";
    }
    return "?";
}

int lock_parse(const char *s, lock_kind *out)
{
    static const lock_kind all[] = { LK_NONE, LK_TAS, LK_CAS, LK_TWO, LK_MUTEX };
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) {
        if (strcmp(s, lock_name(all[i])) == 0) { *out = all[i]; return 0; }
    }
    return -1;
}
