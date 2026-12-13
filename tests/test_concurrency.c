#define _POSIX_C_SOURCE 200809L

#include "threadpool.h"

#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
static void sleep_ms(uint64_t ms) {
    Sleep((DWORD)ms);
}
#else
static void sleep_ms(uint64_t ms) {
    struct timespec ts;
    ts.tv_sec  = (time_t)(ms / 1000ULL);
    ts.tv_nsec = (long)((ms % 1000ULL) * 1000000ULL);
    nanosleep(&ts, NULL);
}
#endif

/* --- Test 1 Yardımcıları: 10.000 Eşzamanlı Görev --- */
typedef struct {
    pthread_mutex_t lock;
    int             count;
} counter_ctx_t;

static void increment_task(void *arg) {
    counter_ctx_t *ctx = (counter_ctx_t *)arg;
    pthread_mutex_lock(&ctx->lock);
    ctx->count++;
    pthread_mutex_unlock(&ctx->lock);
}

static void test_high_concurrency_throughput(void) {
    const int TOTAL_TASKS = 10000;
    counter_ctx_t ctx;
    pthread_mutex_init(&ctx.lock, NULL);
    ctx.count = 0;

    threadpool_t *pool = threadpool_create(8, 2048);
    assert(pool != NULL);

    for (int i = 0; i < TOTAL_TASKS; i++) {
        while (threadpool_submit(pool, increment_task, &ctx) == THREADPOOL_ERR_QUEUE_FULL) {
            sleep_ms(1);
        }
    }

    threadpool_wait(pool);
    assert(ctx.count == TOTAL_TASKS);

    assert(threadpool_destroy(pool, SHUTDOWN_GRACEFUL) == THREADPOOL_SUCCESS);
    pthread_mutex_destroy(&ctx.lock);
    printf("[PASS] Test 1: 10.000 eszamanli gorev yarissiz tamamlandi.\n");
}

/* --- Test 2 Yardımcıları: Zamanlayıcı Sıralama Doğruluğu --- */
typedef struct {
    pthread_mutex_t lock;
    int             order[3];
    int             idx;
} order_ctx_t;

typedef struct {
    order_ctx_t *ctx;
    int          id;
} order_item_t;

static void record_order_task(void *arg) {
    order_item_t *item = (order_item_t *)arg;
    pthread_mutex_lock(&item->ctx->lock);
    item->ctx->order[item->ctx->idx++] = item->id;
    pthread_mutex_unlock(&item->ctx->lock);
}

static void test_scheduled_task_ordering(void) {
    order_ctx_t ctx;
    pthread_mutex_init(&ctx.lock, NULL);
    ctx.idx = 0;

    order_item_t t1 = {&ctx, 1}; /* 140 ms sonra */
    order_item_t t2 = {&ctx, 2}; /*  30 ms sonra */
    order_item_t t3 = {&ctx, 3}; /*  80 ms sonra */

    threadpool_t *pool = threadpool_create(4, 16);
    assert(pool != NULL);

    assert(threadpool_schedule(pool, record_order_task, &t1, 140) == THREADPOOL_SUCCESS);
    assert(threadpool_schedule(pool, record_order_task, &t2, 30)  == THREADPOOL_SUCCESS);
    assert(threadpool_schedule(pool, record_order_task, &t3, 80)  == THREADPOOL_SUCCESS);

    threadpool_wait(pool);

    assert(ctx.idx == 3);
    assert(ctx.order[0] == 2);
    assert(ctx.order[1] == 3);
    assert(ctx.order[2] == 1);

    assert(threadpool_destroy(pool, SHUTDOWN_GRACEFUL) == THREADPOOL_SUCCESS);
    pthread_mutex_destroy(&ctx.lock);
    printf("[PASS] Test 2: Zamanlayici gorevleri gecikme sirasina gore calistirdi.\n");
}

/* --- Test 3 Yardımcıları: Recursive Submit (Self-Deadlock Koruması) --- */
typedef struct {
    threadpool_t  *pool;
    counter_ctx_t *counter;
    int            depth;
} recursive_ctx_t;

static void recursive_task(void *arg) {
    recursive_ctx_t *rctx = (recursive_ctx_t *)arg;
    increment_task(rctx->counter);

    if (rctx->depth > 0) {
        recursive_ctx_t *next = (recursive_ctx_t *)malloc(sizeof(recursive_ctx_t));
        assert(next != NULL);
        next->pool    = rctx->pool;
        next->counter = rctx->counter;
        next->depth   = rctx->depth - 1;
        assert(threadpool_submit(rctx->pool, recursive_task, next) == THREADPOOL_SUCCESS);
    }
    free(rctx);
}

static void test_recursive_submit_no_deadlock(void) {
    counter_ctx_t counter;
    pthread_mutex_init(&counter.lock, NULL);
    counter.count = 0;

    threadpool_t *pool = threadpool_create(1, 32);
    assert(pool != NULL);

    recursive_ctx_t *root = (recursive_ctx_t *)malloc(sizeof(recursive_ctx_t));
    assert(root != NULL);
    root->pool    = pool;
    root->counter = &counter;
    root->depth   = 15;

    assert(threadpool_submit(pool, recursive_task, root) == THREADPOOL_SUCCESS);
    threadpool_wait(pool);

    assert(counter.count == 16);
    assert(threadpool_destroy(pool, SHUTDOWN_GRACEFUL) == THREADPOOL_SUCCESS);
    pthread_mutex_destroy(&counter.lock);
    printf("[PASS] Test 3: Ic ice gorev ekleme (self-deadlock) basariyla gecti.\n");
}

/* --- Test 4 & 5: Kuyruk Kapasitesi ve Immediate Shutdown --- */
static void slow_task(void *arg) {
    (void)arg;
    sleep_ms(40);
}

static void test_queue_limits_and_immediate_shutdown(void) {
    threadpool_t *pool = threadpool_create(1, 2);
    assert(pool != NULL);

    assert(threadpool_submit(pool, slow_task, NULL) == THREADPOOL_SUCCESS);
    sleep_ms(10);

    assert(threadpool_submit(pool, slow_task, NULL) == THREADPOOL_SUCCESS);
    assert(threadpool_submit(pool, slow_task, NULL) == THREADPOOL_SUCCESS);
    assert(threadpool_submit(pool, slow_task, NULL) == THREADPOOL_ERR_QUEUE_FULL);

    assert(threadpool_destroy(pool, SHUTDOWN_IMMEDIATE) == THREADPOOL_SUCCESS);
    printf("[PASS] Test 4 & 5: Kuyruk siniri ve Immediate Shutdown dogrulandi.\n");
}

int main(void) {
    printf("=== C Thread Pool & Scheduler Test Paketi Basliyor ===\n");
    test_high_concurrency_throughput();
    test_scheduled_task_ordering();
    test_recursive_submit_no_deadlock();
    test_queue_limits_and_immediate_shutdown();
    printf("=== Tum Testler Basariyla Tamamlandi ===\n");
    return 0;
}
