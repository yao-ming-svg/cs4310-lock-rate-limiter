/*
 * pi_demo.c -- priority inversion, and its fix by priority donation (inheritance).
 *
 *   sudo ./pi_demo none       BROKEN: plain mutex, no donation
 *   sudo ./pi_demo inherit    FIXED:  PTHREAD_PRIO_INHERIT -- the lock holder is boosted to the
 *                             priority of the highest-priority waiter while it holds the lock
 *
 * Three real-time threads (SCHED_FIFO), all pinned to ONE cpu so they must share it:
 *
 *      L  priority 10   takes the lock, then needs 200 ms of CPU inside the critical section
 *      M  priority 20   never touches the lock, just needs 500 ms of CPU
 *      H  priority 30   wants the lock; we time how long it waits to get it
 *
 * Timeline: L takes the lock and starts working. 20 ms later M becomes runnable and, being higher
 * priority than L, preempts it. 20 ms after that H becomes runnable, preempts M, and blocks on the
 * lock L holds. Now only M and L are runnable, M outranks L, so M runs to completion while the
 * highest-priority thread in the system sits blocked on the lowest. That is the inversion.
 *
 *   without donation: H waits ~ (L's remaining work) + (all of M)   about 0.7 s
 *   with donation:    H waits ~ (L's remaining work)                about 0.2 s
 *
 * SCHED_FIFO needs root (or CAP_SYS_NICE) and at least 2 CPUs. The demo threads run on the LAST cpu;
 * this main thread is pinned to cpu 0 so it keeps running and can start the others on schedule.
 *
 * BUSY-WAITING JUSTIFICATION: burn_cpu_ms() spins on purpose. M and L are standing in for
 * CPU-bound work, and the demonstration only works if they really consume the CPU instead of
 * sleeping. It is measured in thread CPU time, so time spent preempted does not count as work.
 * The experiment keeps all real-time work well under the kernel's 95% RT throttle (950 ms/s).
 *
 * AI assistance: drafted and revised with Claude (Anthropic); built and run by the author.
 *   See README.md, "Credits and attribution".
 */
#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define L_PRIO 10
#define M_PRIO 20
#define H_PRIO 30
#define L_WORK_MS 200
#define M_WORK_MS 500

static pthread_mutex_t mtx;
static atomic_int l_holds_lock;
static double h_wait_s;

static double mono(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + t.tv_nsec / 1e9;
}

/* burn `ms` milliseconds of THIS THREAD's CPU time */
static void burn_cpu_ms(int ms)
{
    struct timespec t0, t;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t0);
    do {
        clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    } while ((t.tv_sec - t0.tv_sec) * 1000.0 + (t.tv_nsec - t0.tv_nsec) / 1e6 < ms);
}

static void *thread_l(void *arg)
{
    (void)arg;
    pthread_mutex_lock(&mtx);
    atomic_store(&l_holds_lock, 1);
    burn_cpu_ms(L_WORK_MS);                    /* the critical section */
    pthread_mutex_unlock(&mtx);
    return NULL;
}

static void *thread_m(void *arg)
{
    (void)arg;
    burn_cpu_ms(M_WORK_MS);                    /* medium priority, no lock at all */
    return NULL;
}

static void *thread_h(void *arg)
{
    (void)arg;
    double t0 = mono();
    pthread_mutex_lock(&mtx);
    h_wait_s = mono() - t0;
    pthread_mutex_unlock(&mtx);
    return NULL;
}

static void spawn(pthread_t *t, void *(*fn)(void *), int prio, int cpu)
{
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setinheritsched(&a, PTHREAD_EXPLICIT_SCHED);
    pthread_attr_setschedpolicy(&a, SCHED_FIFO);
    struct sched_param sp = { .sched_priority = prio };
    pthread_attr_setschedparam(&a, &sp);
    cpu_set_t set;
    CPU_ZERO(&set);
    CPU_SET(cpu, &set);
    pthread_attr_setaffinity_np(&a, sizeof set, &set);
    int rc = pthread_create(t, &a, fn, NULL);
    if (rc != 0) {
        fprintf(stderr, "pthread_create (SCHED_FIFO prio %d): %s\n", prio, strerror(rc));
        if (rc == EPERM) fprintf(stderr, "Real-time priorities need root: run with sudo.\n");
        exit(2);
    }
    pthread_attr_destroy(&a);
}

int main(int argc, char *argv[])
{
    if (argc != 2 || (strcmp(argv[1], "none") != 0 && strcmp(argv[1], "inherit") != 0)) {
        fprintf(stderr, "usage: sudo %s none|inherit\n", argv[0]);
        return 2;
    }
    int inherit = strcmp(argv[1], "inherit") == 0;

    long ncpu = sysconf(_SC_NPROCESSORS_ONLN);
    if (ncpu < 2) { fprintf(stderr, "needs at least 2 CPUs\n"); return 2; }
    int demo_cpu = (int)ncpu - 1;

    cpu_set_t me;
    CPU_ZERO(&me);
    CPU_SET(0, &me);
    sched_setaffinity(0, sizeof me, &me);      /* keep main off the demo cpu */

    pthread_mutexattr_t ma;
    pthread_mutexattr_init(&ma);
    pthread_mutexattr_setprotocol(&ma, inherit ? PTHREAD_PRIO_INHERIT : PTHREAD_PRIO_NONE);
    pthread_mutex_init(&mtx, &ma);

    printf("mode: %s   (L=%d M=%d H=%d, all pinned to cpu %d)\n",
           inherit ? "priority inheritance ON (fixed)" : "no donation (broken)",
           L_PRIO, M_PRIO, H_PRIO, demo_cpu);

    pthread_t tl, tm, th;
    double start = mono();
    spawn(&tl, thread_l, L_PRIO, demo_cpu);
    while (!atomic_load(&l_holds_lock)) usleep(1000);   /* wait until L really holds the lock */
    usleep(20000);
    spawn(&tm, thread_m, M_PRIO, demo_cpu);
    usleep(20000);
    spawn(&th, thread_h, H_PRIO, demo_cpu);

    pthread_join(th, NULL);
    pthread_join(tm, NULL);
    pthread_join(tl, NULL);

    printf("H waited %.3f s for the lock   (whole demo took %.3f s)\n", h_wait_s, mono() - start);
    printf("expected: %s\n", inherit ? "about 0.2 s (only L's remaining critical section)"
                                     : "about 0.7 s (L's remaining work PLUS all of M's 0.5 s)");
    return 0;
}
