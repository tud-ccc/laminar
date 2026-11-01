#include <pthread.h>
#include <stdio.h>
#include <stdint.h>
#include <time.h>
#include <stdatomic.h>

#ifndef CORES
#define CORES 1
#endif

/* One startup_N declaration per possible core count. */
extern void init_0(void);
#if CORES > 1
extern void init_1(void);
#endif
#if CORES > 2
extern void init_2(void);
#endif
#if CORES > 3
extern void init_3(void);
#endif
#if CORES > 4
extern void init_4(void);
#endif

static int64_t _phys_start_ns = 0;

/* Debug helpers: printed to stderr so they don't interleave with benchmark
   JSON on stdout.  Compile with -DRFLOW_DEBUG_SYNC to enable. */
#ifdef RFLOW_DEBUG_SYNC
static _Atomic int _dbg_seq = 0;

void __rflow_debug_signal(const char* sp_name) {
    int seq = atomic_fetch_add_explicit(&_dbg_seq, 1, memory_order_relaxed);
    fprintf(stderr, "[SYNC %5d] SIGNAL  %s  tid=%lu\n",
            seq, sp_name, (unsigned long)pthread_self());
    fflush(stderr);
}

void __rflow_debug_await_enter(const char* sp_name) {
    int seq = atomic_fetch_add_explicit(&_dbg_seq, 1, memory_order_relaxed);
    fprintf(stderr, "[SYNC %5d] AWAIT   %s  tid=%lu  (enter)\n",
            seq, sp_name, (unsigned long)pthread_self());
    fflush(stderr);
}

void __rflow_debug_await_exit(const char* sp_name) {
    int seq = atomic_fetch_add_explicit(&_dbg_seq, 1, memory_order_relaxed);
    fprintf(stderr, "[SYNC %5d] AWAIT   %s  tid=%lu  (exit)\n",
            seq, sp_name, (unsigned long)pthread_self());
    fflush(stderr);
}
#else
void __rflow_debug_signal(const char* sp_name) { (void)sp_name; }
void __rflow_debug_await_enter(const char* sp_name) { (void)sp_name; }
void __rflow_debug_await_exit(const char* sp_name) { (void)sp_name; }
#endif

int64_t __rflow_get_physical_start(void) {
    return _phys_start_ns;
}

void __rflow_delay_until(int64_t base_ns, int64_t offset_ns) {
    //struct timespec ts;
    //int64_t target = base_ns + offset_ns;
    //ts.tv_sec  = target / 1000000000LL;
    //ts.tv_nsec = target % 1000000000LL;
    //clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, NULL);
}

typedef void (*startup_fn)(void);

static startup_fn STARTUP_FNS[] = {
    init_0,
#if CORES > 1
    init_1,
#endif
#if CORES > 2
    init_2,
#endif
#if CORES > 3
    init_3,
#endif
#if CORES > 4
    init_4,
#endif
};

static void* run_core(void* arg) {
    int core = (int)(intptr_t)arg;
    STARTUP_FNS[core]();
    return NULL;
}

int main(void) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    _phys_start_ns = (int64_t)now.tv_sec * 1000000000LL + now.tv_nsec;

    pthread_t threads[CORES];
    for (int i = 0; i < CORES; i++)
        pthread_create(&threads[i], NULL, run_core, (void*)(intptr_t)i);
    for (int i = 0; i < CORES; i++)
        pthread_join(threads[i], NULL);
    return 0;
}
