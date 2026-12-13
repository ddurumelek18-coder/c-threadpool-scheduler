#define _POSIX_C_SOURCE 200809L

#include "threadpool.h"
#include "min_heap.h"

#include <pthread.h>
#include <stdlib.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#endif

typedef enum {
    POOL_RUNNING            = 0,
    POOL_SHUTDOWN_IMMEDIATE = 1,
    POOL_SHUTDOWN_GRACEFUL  = 2
} pool_state_t;

struct threadpool {
    pthread_mutex_t lock;
    pthread_cond_t  notify;
    pthread_cond_t  all_idle;
    pthread_t      *threads;
    size_t          thread_count;
    size_t          active_workers;
    min_heap_t      queue;
    pool_state_t    state;
    int             use_monotonic_cond;
};

/* Sistem saati değişimlerinden etkilenmeyen monotonik milisaniye sayacı */
static uint64_t get_monotonic_ms(void) {
#ifdef _WIN32
    return (uint64_t)GetTickCount64();
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)(ts.tv_nsec / 1000000ULL);
#endif
}

/* pthread_cond_timedwait için mutlak hedef zaman (timespec) hesaplar */
static void compute_cond_deadline(int use_monotonic, uint64_t delay_ms, struct timespec *out_ts) {
#if !defined(_WIN32) && defined(CLOCK_MONOTONIC)
    clockid_t clk = use_monotonic ? CLOCK_MONOTONIC : CLOCK_REALTIME;
#else
    (void)use_monotonic;
    clockid_t clk = CLOCK_REALTIME;
#endif
    clock_gettime(clk, out_ts);

    uint64_t add_sec  = delay_ms / 1000ULL;
    uint64_t add_nsec = (delay_ms % 1000ULL) * 1000000ULL;

    out_ts->tv_sec  += (time_t)add_sec;
    out_ts->tv_nsec += (long)add_nsec;

    if (out_ts->tv_nsec >= 1000000000L) {
        out_ts->tv_sec  += 1;
        out_ts->tv_nsec -= 1000000000L;
    }
}

static void *worker_loop(void *arg) {
    threadpool_t *pool = (threadpool_t *)arg;

    while (1) {
        scheduled_task_t next_task;

        pthread_mutex_lock(&pool->lock);

        while (1) {
            if (pool->state == POOL_SHUTDOWN_IMMEDIATE) {
                pthread_mutex_unlock(&pool->lock);
                return NULL;
            }

            if (min_heap_is_empty(&pool->queue)) {
                if (pool->state == POOL_SHUTDOWN_GRACEFUL) {
                    pthread_mutex_unlock(&pool->lock);
                    return NULL;
                }
                pthread_cond_wait(&pool->notify, &pool->lock);
                continue;
            }

            min_heap_peek(&pool->queue, &next_task);
            uint64_t now_ms = get_monotonic_ms();

            if (next_task.run_at_ms <= now_ms) {
                /* Çalışma zamanı gelen görevi kuyruktan çıkar */
                min_heap_pop(&pool->queue, &next_task);
                pool->active_workers++;
                break;
            }

            /* En erken görevin zamanı gelene kadar CPU tüketmeden uyu */
            uint64_t remaining_ms = next_task.run_at_ms - now_ms;
            struct timespec deadline;
            compute_cond_deadline(pool->use_monotonic_cond, remaining_ms, &deadline);
            pthread_cond_timedwait(&pool->notify, &pool->lock, &deadline);
        }

        /* Görev çalıştırılmadan önce kilit bırakılır (Self-deadlock koruması) */
        pthread_mutex_unlock(&pool->lock);

        next_task.fn(next_task.arg);

        pthread_mutex_lock(&pool->lock);
        pool->active_workers--;
        if (min_heap_is_empty(&pool->queue) && pool->active_workers == 0) {
            pthread_cond_broadcast(&pool->all_idle);
        }
        pthread_mutex_unlock(&pool->lock);
    }

    return NULL;
}

threadpool_t *threadpool_create(size_t num_threads, size_t max_queue_size) {
    if (num_threads == 0 || max_queue_size == 0) {
        return NULL;
    }

    threadpool_t *pool = (threadpool_t *)calloc(1, sizeof(threadpool_t));
    if (!pool) {
        return NULL;
    }

    if (min_heap_init(&pool->queue, max_queue_size) != THREADPOOL_SUCCESS) {
        free(pool);
        return NULL;
    }

    pool->threads = (pthread_t *)malloc(num_threads * sizeof(pthread_t));
    if (!pool->threads) {
        min_heap_destroy(&pool->queue);
        free(pool);
        return NULL;
    }

    if (pthread_mutex_init(&pool->lock, NULL) != 0) {
        free(pool->threads);
        min_heap_destroy(&pool->queue);
        free(pool);
        return NULL;
    }

    pthread_condattr_t cond_attr;
    pthread_condattr_init(&cond_attr);
#if !defined(_WIN32) && defined(CLOCK_MONOTONIC)
    if (pthread_condattr_setclock(&cond_attr, CLOCK_MONOTONIC) == 0) {
        pool->use_monotonic_cond = 1;
    }
#endif

    if (pthread_cond_init(&pool->notify, &cond_attr) != 0) {
        pthread_condattr_destroy(&cond_attr);
        pthread_mutex_destroy(&pool->lock);
        free(pool->threads);
        min_heap_destroy(&pool->queue);
        free(pool);
        return NULL;
    }
    pthread_condattr_destroy(&cond_attr);

    if (pthread_cond_init(&pool->all_idle, NULL) != 0) {
        pthread_cond_destroy(&pool->notify);
        pthread_mutex_destroy(&pool->lock);
        free(pool->threads);
        min_heap_destroy(&pool->queue);
        free(pool);
        return NULL;
    }

    pool->thread_count   = num_threads;
    pool->active_workers = 0;
    pool->state          = POOL_RUNNING;

    for (size_t i = 0; i < num_threads; i++) {
        if (pthread_create(&pool->threads[i], NULL, worker_loop, pool) != 0) {
            /* Kısmi oluşturma hatasında başlayan thread'leri güvenle kapat */
            pthread_mutex_lock(&pool->lock);
            pool->state = POOL_SHUTDOWN_IMMEDIATE;
            pthread_cond_broadcast(&pool->notify);
            pthread_mutex_unlock(&pool->lock);

            for (size_t j = 0; j < i; j++) {
                pthread_join(pool->threads[j], NULL);
            }

            pthread_cond_destroy(&pool->all_idle);
            pthread_cond_destroy(&pool->notify);
            pthread_mutex_destroy(&pool->lock);
            free(pool->threads);
            min_heap_destroy(&pool->queue);
            free(pool);
            return NULL;
        }
    }

    return pool;
}

int threadpool_schedule(threadpool_t *pool, task_fn fn, void *arg, uint64_t delay_ms) {
    if (!pool || !fn) {
        return THREADPOOL_ERR_INVALID;
    }

    pthread_mutex_lock(&pool->lock);

    if (pool->state != POOL_RUNNING) {
        pthread_mutex_unlock(&pool->lock);
        return THREADPOOL_ERR_SHUTDOWN;
    }

    uint64_t now_ms    = get_monotonic_ms();
    uint64_t run_at_ms = (delay_ms > UINT64_MAX - now_ms) ? UINT64_MAX : (now_ms + delay_ms);

    int status = min_heap_push(&pool->queue, fn, arg, run_at_ms);
    if (status == THREADPOOL_SUCCESS) {
        pthread_cond_signal(&pool->notify);
    }

    pthread_mutex_unlock(&pool->lock);
    return status;
}

int threadpool_submit(threadpool_t *pool, task_fn fn, void *arg) {
    return threadpool_schedule(pool, fn, arg, 0);
}

void threadpool_wait(threadpool_t *pool) {
    if (!pool) {
        return;
    }

    pthread_mutex_lock(&pool->lock);
    while (pool->state != POOL_SHUTDOWN_IMMEDIATE &&
           (!min_heap_is_empty(&pool->queue) || pool->active_workers > 0)) {
        pthread_cond_wait(&pool->all_idle, &pool->lock);
    }
    pthread_mutex_unlock(&pool->lock);
}

int threadpool_destroy(threadpool_t *pool, shutdown_mode_t mode) {
    if (!pool) {
        return THREADPOOL_ERR_INVALID;
    }
    if (mode != SHUTDOWN_IMMEDIATE && mode != SHUTDOWN_GRACEFUL) {
        return THREADPOOL_ERR_INVALID;
    }

    pthread_mutex_lock(&pool->lock);

    if (pool->state != POOL_RUNNING) {
        pthread_mutex_unlock(&pool->lock);
        return THREADPOOL_ERR_SHUTDOWN;
    }

    pool->state = (mode == SHUTDOWN_GRACEFUL) ? POOL_SHUTDOWN_GRACEFUL : POOL_SHUTDOWN_IMMEDIATE;
    pthread_cond_broadcast(&pool->notify);
    pthread_cond_broadcast(&pool->all_idle);

    pthread_mutex_unlock(&pool->lock);

    /* pthread_join işlemleri deadlock riskini önlemek için kilit dışında yapılır */
    for (size_t i = 0; i < pool->thread_count; i++) {
        pthread_join(pool->threads[i], NULL);
    }

    pthread_cond_destroy(&pool->all_idle);
    pthread_cond_destroy(&pool->notify);
    pthread_mutex_destroy(&pool->lock);
    free(pool->threads);
    min_heap_destroy(&pool->queue);
    free(pool);

    return THREADPOOL_SUCCESS;
}
