/*
 * bench.c -- throughput, acquisition latency, CPU cost and context switches of each lock
 *            under contention.
 *
 *   ./bench LOCK THREADS CS_ITERS [SECONDS=2] [REPS=5] [SPIN_LIMIT=2000] [THINK_ITERS=0]
 *   ./bench --header                         print the CSV header and exit
 *
 *   LOCK       tas | cas | two | mutex
 *   CS_ITERS   work done INSIDE the critical section, in loop iterations (0 = just counter++).
 *              "short" critical section: 0.   "long" critical section: 2000.
 *   THINK      work done OUTSIDE the lock between requests (0 = maximum contention).
 *
 * Every thread loops: lock; counter++; work(CS_ITERS); unlock; work(THINK).  Threads start
 * together at a barrier and run for SECONDS of wall time. The run is repeated REPS times.
 *
 * Prints ONE summary CSV line on stdout (medians over the reps; min/max where the spread matters):
 *   ops_per_s            total lock acquisitions per second
 *   cpu_us_per_op        user+system CPU microseconds per acquisition (getrusage), i.e. what a
 *                        spinning thread costs even while it does nothing useful
 *   vcsw_per_kop         voluntary context switches per 1000 acquisitions (the thread slept)
 *   ivcsw_per_kop        involuntary context switches per 1000 acquisitions (the kernel preempted it)
 *   fair_min_over_max    fewest acquisitions by any thread / most acquisitions by any thread
 *                        (1.0 = perfectly fair, ~0 = one thread starved)
 *   lat_p50/p95/p99_ns   time spent INSIDE lock_acquire(), sampled (see SAMPLING below)
 *   check                counter == total acquisitions, i.e. mutual exclusion held
 * If the environment variable BENCH_RAW names a file, one line per rep is appended to it, so the
 * summary can be recomputed from raw data.
 *
 * SAMPLING. Reading the clock costs ~20-30 ns, which would distort a 9 ns acquire. So only every
 * SAMPLE_EVERY-th acquisition of each thread is timed (256 for the short critical section, 4 for
 * the long one, where the clock is cheap next to the work). Latencies go into a log-linear
 * histogram (32 sub-buckets per power of two, so a reported percentile is within ~3% of the true
 * value); the reported number is the bucket midpoint. The timing itself is a floor of ~20-30 ns
 * on every latency reported here.
 *
 * AI assistance: drafted and revised with Claude (Anthropic); built and run by the author.
 *   See README.md, "Credits and attribution".
 */
#define _GNU_SOURCE
#include "lock.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <time.h>

#define MAXT 64
#define MAXREPS 64
#define NBUCKET 2048          /* 64 powers of two x 32 sub-buckets */

typedef struct {
    _Alignas(64) long ops;    /* own cache line: no false sharing in the statistics */
    long tick;
    uint32_t hist[NBUCKET];
} slot_t;

static lock_t lk;
static pthread_barrier_t start_line;
static atomic_int stop;
static long counter;                 /* protected by lk */
static long cs_iters, think_iters, sample_every;
static slot_t slots[MAXT];

static void work(long n)
{
    volatile long x = 0;
    for (long i = 0; i < n; i++) x += i;
}

static inline uint64_t now_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec;
}

/* log-linear histogram index: exact below 32 ns, then 32 sub-buckets per power of two */
static inline unsigned bucket_of(uint64_t v)
{
    if (v < 32) return (unsigned)v;
    unsigned e = 63u - (unsigned)__builtin_clzll(v);          /* floor(log2 v), >= 5 */
    unsigned sub = (unsigned)((v >> (e - 5)) & 31u);
    unsigned idx = (e - 4) * 32u + sub;
    return idx < NBUCKET ? idx : NBUCKET - 1;
}

static double bucket_mid(unsigned idx)
{
    if (idx < 32) return (double)idx;
    unsigned e = idx / 32u + 4u, sub = idx % 32u;
    double lo = (double)((uint64_t)(32u + sub) << (e - 5));
    double width = (double)(1ull << (e - 5));
    return lo + width / 2.0;
}

static void *worker(void *arg)
{
    slot_t *me = arg;
    pthread_barrier_wait(&start_line);
    while (!atomic_load_explicit(&stop, memory_order_relaxed)) {
        if (++me->tick >= sample_every) {
            me->tick = 0;
            uint64_t t0 = now_ns();
            lock_acquire(&lk);
            uint64_t t1 = now_ns();
            me->hist[bucket_of(t1 - t0)]++;
        } else {
            lock_acquire(&lk);
        }
        counter++;
        if (cs_iters) work(cs_iters);
        lock_release(&lk);
        me->ops++;
        if (think_iters) work(think_iters);
    }
    return NULL;
}

static double cpu_seconds(const struct rusage *ru)
{
    return (double)ru->ru_utime.tv_sec + ru->ru_utime.tv_usec / 1e6 +
           (double)ru->ru_stime.tv_sec + ru->ru_stime.tv_usec / 1e6;
}

static double wall_seconds(void)
{
    return (double)now_ns() / 1e9;
}

static int cmp_double(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

/* sorts a copy; with an odd number of reps this is the true median */
static double median(const double *v, int n)
{
    double s[MAXREPS];
    for (int i = 0; i < n; i++) s[i] = v[i];
    qsort(s, (size_t)n, sizeof(double), cmp_double);
    return s[n / 2];
}

static double vmin(const double *v, int n) { double m = v[0]; for (int i = 1; i < n; i++) if (v[i] < m) m = v[i]; return m; }
static double vmax(const double *v, int n) { double m = v[0]; for (int i = 1; i < n; i++) if (v[i] > m) m = v[i]; return m; }

/* p in whole percent (50, 95, 99); h = merged histogram */
static double percentile(const uint64_t *h, uint64_t total, unsigned p)
{
    if (total == 0) return 0;
    uint64_t need = (total * p + 99) / 100, cum = 0;
    for (unsigned i = 0; i < NBUCKET; i++) {
        cum += h[i];
        if (cum >= need) return bucket_mid(i);
    }
    return bucket_mid(NBUCKET - 1);
}

static const char *HEADER =
    "lock,threads,cs_iters,spin_limit,think,reps,secs,"
    "ops_per_s_median,ops_per_s_min,ops_per_s_max,cpu_s_median,cpu_us_per_op_median,"
    "vcsw_per_kop_median,ivcsw_per_kop_median,fair_min_over_max_median,"
    "lat_p50_ns_median,lat_p95_ns_median,lat_p99_ns_median,lat_p99_ns_min,lat_p99_ns_max,"
    "sample_every,check";

int main(int argc, char *argv[])
{
    if (argc == 2 && strcmp(argv[1], "--header") == 0) { puts(HEADER); return 0; }

    lock_kind kind;
    if (argc < 4 || lock_parse(argv[1], &kind) != 0 || kind == LK_NONE) {
        fprintf(stderr, "usage: %s tas|cas|two|mutex THREADS CS_ITERS [seconds=2] [reps=5] [spin_limit=2000] [think=0]\n"
                        "       %s --header\n", argv[0], argv[0]);
        return 2;
    }
    int nthreads = atoi(argv[2]);
    cs_iters = atol(argv[3]);
    double seconds = argc > 4 ? atof(argv[4]) : 2.0;
    int reps = argc > 5 ? atoi(argv[5]) : 5;
    long spin = argc > 6 ? atol(argv[6]) : 2000;
    think_iters = argc > 7 ? atol(argv[7]) : 0;
    if (nthreads < 1 || nthreads > MAXT || reps < 1 || reps > MAXREPS || seconds <= 0 || cs_iters < 0) {
        fprintf(stderr, "bad arguments\n");
        return 2;
    }
    sample_every = cs_iters ? 4 : 256;

    const char *raw_path = getenv("BENCH_RAW");
    FILE *raw = raw_path ? fopen(raw_path, "a") : NULL;
    if (raw_path && !raw) { perror("BENCH_RAW"); return 2; }

    double thr[MAXREPS], cpu_s[MAXREPS], cpo[MAXREPS], vcs[MAXREPS], ivc[MAXREPS], fair[MAXREPS];
    double p50[MAXREPS], p95[MAXREPS], p99[MAXREPS];
    int all_ok = 1;

    for (int r = 0; r < reps; r++) {
        lock_init(&lk, kind, spin);
        counter = 0;
        atomic_store(&stop, 0);
        for (int i = 0; i < nthreads; i++) {
            slots[i].ops = 0;
            slots[i].tick = 0;
            for (int b = 0; b < NBUCKET; b++) slots[i].hist[b] = 0;
        }

        pthread_t t[MAXT];
        pthread_barrier_init(&start_line, NULL, (unsigned)nthreads + 1);
        for (int i = 0; i < nthreads; i++)
            if (pthread_create(&t[i], NULL, worker, &slots[i]) != 0) { perror("pthread_create"); return 2; }

        pthread_barrier_wait(&start_line);
        struct rusage ru0, ru1;
        getrusage(RUSAGE_SELF, &ru0);
        double w0 = wall_seconds();
        struct timespec nap = { (time_t)seconds, (long)((seconds - (time_t)seconds) * 1e9) };
        nanosleep(&nap, NULL);                       /* main sleeps; it is not part of the contention */
        atomic_store(&stop, 1);
        for (int i = 0; i < nthreads; i++) pthread_join(t[i], NULL);
        double w1 = wall_seconds();
        getrusage(RUSAGE_SELF, &ru1);

        long total = 0, lo = -1, hi = 0;
        static uint64_t merged[NBUCKET];
        uint64_t nsamples = 0;
        for (int b = 0; b < NBUCKET; b++) merged[b] = 0;
        for (int i = 0; i < nthreads; i++) {
            total += slots[i].ops;
            if (lo < 0 || slots[i].ops < lo) lo = slots[i].ops;
            if (slots[i].ops > hi) hi = slots[i].ops;
            for (int b = 0; b < NBUCKET; b++) { merged[b] += slots[i].hist[b]; nsamples += slots[i].hist[b]; }
        }
        if (counter != total) all_ok = 0;

        double cpu = cpu_seconds(&ru1) - cpu_seconds(&ru0);
        thr[r]  = total / (w1 - w0);
        cpu_s[r] = cpu;
        cpo[r]  = total ? cpu / total * 1e6 : 0;
        vcs[r]  = total ? (double)(ru1.ru_nvcsw - ru0.ru_nvcsw) / total * 1000.0 : 0;
        ivc[r]  = total ? (double)(ru1.ru_nivcsw - ru0.ru_nivcsw) / total * 1000.0 : 0;
        fair[r] = hi ? (double)lo / (double)hi : 0;
        p50[r]  = percentile(merged, nsamples, 50);
        p95[r]  = percentile(merged, nsamples, 95);
        p99[r]  = percentile(merged, nsamples, 99);

        if (raw)
            fprintf(raw, "%s,%d,%ld,%ld,%d,%.0f,%.4f,%.4f,%.4f,%.4f,%.1f,%.1f,%.1f\n",
                    lock_name(kind), nthreads, cs_iters, spin, r, thr[r], cpo[r], vcs[r], ivc[r],
                    fair[r], p50[r], p95[r], p99[r]);

        pthread_barrier_destroy(&start_line);
        lock_destroy(&lk);
    }
    if (raw) fclose(raw);

    printf("%s,%d,%ld,%ld,%ld,%d,%.1f,%.0f,%.0f,%.0f,%.3f,%.4f,%.4f,%.4f,%.4f,%.1f,%.1f,%.1f,%.1f,%.1f,%ld,%s\n",
           lock_name(kind), nthreads, cs_iters, spin, think_iters, reps, seconds,
           median(thr, reps), vmin(thr, reps), vmax(thr, reps), median(cpu_s, reps), median(cpo, reps),
           median(vcs, reps), median(ivc, reps), median(fair, reps),
           median(p50, reps), median(p95, reps), median(p99, reps), vmin(p99, reps), vmax(p99, reps),
           sample_every, all_ok ? "ok" : "MUTEX-VIOLATED");
    return all_ok ? 0 : 1;
}
