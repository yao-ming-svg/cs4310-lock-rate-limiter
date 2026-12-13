/*
 * lock.h -- three hand-built locks for Project 1 (API rate limiter).
 *
 *   LK_TAS : test&set spinlock        (atomic_flag_test_and_set)
 *   LK_CAS : compare&swap spinlock    (atomic_compare_exchange_weak)
 *   LK_TWO : two-phase lock           (spin up to spin_limit tries, then block on a condvar)
 *   LK_MUTEX : plain pthread_mutex_t  (the obvious off-the-shelf baseline; not hand-built)
 *   LK_NONE : no lock at all          (the deliberately BROKEN version)
 *
 * All of them share one interface so the stress test and the benchmark can swap them.
 *
 * AI assistance: drafted and revised with Claude (Anthropic); built and run by the author.
 *   See README.md, "Credits and attribution".
 */
#ifndef LOCK_H
#define LOCK_H

#include <pthread.h>
#include <stdatomic.h>

typedef enum { LK_NONE, LK_TAS, LK_CAS, LK_TWO, LK_MUTEX } lock_kind;

typedef struct {
    lock_kind kind;
    long spin_limit;          /* LK_TWO: spin attempts before blocking */
    atomic_flag tas;          /* LK_TAS */
    atomic_int word;          /* LK_CAS and LK_TWO: 0 = free, 1 = held */
    atomic_int waiters;       /* LK_TWO: threads blocked or about to block */
    pthread_mutex_t m;        /* LK_TWO: protects the condvar only, never the data; LK_MUTEX: the lock itself */
    pthread_cond_t cv;
} lock_t;

void lock_init(lock_t *l, lock_kind kind, long spin_limit);
void lock_destroy(lock_t *l);
void lock_acquire(lock_t *l);
void lock_release(lock_t *l);

const char *lock_name(lock_kind k);
int lock_parse(const char *s, lock_kind *out);    /* "none" "tas" "cas" "two" "mutex"; 0 on success */

#endif
