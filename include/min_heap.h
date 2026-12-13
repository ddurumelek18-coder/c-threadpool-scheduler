#ifndef MIN_HEAP_H
#define MIN_HEAP_H

#include "threadpool.h"
#include <stddef.h>
#include <stdint.h>

typedef struct {
    task_fn  fn;
    void    *arg;
    uint64_t run_at_ms; /* Görevin çalışacağı hedef monotonik zaman (ms) */
    uint64_t seq;       /* Eşit zaman damgalı görevlerde FIFO sırasını korur */
} scheduled_task_t;

typedef struct {
    scheduled_task_t *data;
    size_t            size;
    size_t            capacity;
    uint64_t          next_seq;
} min_heap_t;

int    min_heap_init(min_heap_t *heap, size_t capacity);
void   min_heap_destroy(min_heap_t *heap);
int    min_heap_push(min_heap_t *heap, task_fn fn, void *arg, uint64_t run_at_ms);
int    min_heap_peek(const min_heap_t *heap, scheduled_task_t *out_task);
int    min_heap_pop(min_heap_t *heap, scheduled_task_t *out_task);
size_t min_heap_size(const min_heap_t *heap);
int    min_heap_is_empty(const min_heap_t *heap);

#endif /* MIN_HEAP_H */
