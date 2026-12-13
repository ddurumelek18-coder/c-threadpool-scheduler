#include "min_heap.h"
#include <stdlib.h>

static int task_is_earlier(const scheduled_task_t *a, const scheduled_task_t *b) {
    if (a->run_at_ms != b->run_at_ms) {
        return a->run_at_ms < b->run_at_ms;
    }
    return a->seq < b->seq;
}

static void swap_tasks(scheduled_task_t *a, scheduled_task_t *b) {
    scheduled_task_t tmp = *a;
    *a = *b;
    *b = tmp;
}

static void sift_up(min_heap_t *heap, size_t idx) {
    while (idx > 0) {
        size_t parent = (idx - 1) / 2;
        if (task_is_earlier(&heap->data[idx], &heap->data[parent])) {
            swap_tasks(&heap->data[idx], &heap->data[parent]);
            idx = parent;
        } else {
            break;
        }
    }
}

static void sift_down(min_heap_t *heap, size_t idx) {
    while (1) {
        size_t smallest = idx;
        size_t left     = 2 * idx + 1;
        size_t right    = 2 * idx + 2;

        if (left < heap->size && task_is_earlier(&heap->data[left], &heap->data[smallest])) {
            smallest = left;
        }
        if (right < heap->size && task_is_earlier(&heap->data[right], &heap->data[smallest])) {
            smallest = right;
        }

        if (smallest != idx) {
            swap_tasks(&heap->data[idx], &heap->data[smallest]);
            idx = smallest;
        } else {
            break;
        }
    }
}

int min_heap_init(min_heap_t *heap, size_t capacity) {
    if (!heap || capacity == 0) {
        return THREADPOOL_ERR_INVALID;
    }

    heap->data = (scheduled_task_t *)malloc(capacity * sizeof(scheduled_task_t));
    if (!heap->data) {
        return THREADPOOL_ERR_MEMORY;
    }

    heap->size     = 0;
    heap->capacity = capacity;
    heap->next_seq = 0;
    return THREADPOOL_SUCCESS;
}

void min_heap_destroy(min_heap_t *heap) {
    if (!heap) {
        return;
    }
    free(heap->data);
    heap->data     = NULL;
    heap->size     = 0;
    heap->capacity = 0;
}

int min_heap_push(min_heap_t *heap, task_fn fn, void *arg, uint64_t run_at_ms) {
    if (!heap || !fn) {
        return THREADPOOL_ERR_INVALID;
    }
    if (heap->size >= heap->capacity) {
        return THREADPOOL_ERR_QUEUE_FULL;
    }

    size_t idx = heap->size;
    heap->data[idx].fn        = fn;
    heap->data[idx].arg       = arg;
    heap->data[idx].run_at_ms = run_at_ms;
    heap->data[idx].seq       = heap->next_seq++;

    heap->size++;
    sift_up(heap, idx);
    return THREADPOOL_SUCCESS;
}

int min_heap_peek(const min_heap_t *heap, scheduled_task_t *out_task) {
    if (!heap || !out_task || heap->size == 0) {
        return -1;
    }
    *out_task = heap->data[0];
    return 0;
}

int min_heap_pop(min_heap_t *heap, scheduled_task_t *out_task) {
    if (!heap || !out_task || heap->size == 0) {
        return -1;
    }

    *out_task = heap->data[0];
    heap->size--;

    if (heap->size > 0) {
        heap->data[0] = heap->data[heap->size];
        sift_down(heap, 0);
    }
    return 0;
}

size_t min_heap_size(const min_heap_t *heap) {
    return heap ? heap->size : 0;
}

int min_heap_is_empty(const min_heap_t *heap) {
    return (!heap || heap->size == 0) ? 1 : 0;
}
