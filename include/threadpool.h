#ifndef THREADPOOL_H
#define THREADPOOL_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Kütüphane genelinde kullanılan durum ve hata kodları */
typedef enum {
    THREADPOOL_SUCCESS        =  0,
    THREADPOOL_ERR_INVALID    = -1, /* NULL pointer veya geçersiz parametre */
    THREADPOOL_ERR_QUEUE_FULL = -2, /* Görev kuyruğu maksimum kapasitede */
    THREADPOOL_ERR_SHUTDOWN   = -3, /* Havuz kapanma sürecinde, yeni görev reddedildi */
    THREADPOOL_ERR_MEMORY     = -4, /* Dinamik bellek ayırma (malloc) hatası */
    THREADPOOL_ERR_SYSTEM     = -5  /* pthread veya sistem saati hatası */
} threadpool_status_t;

/* Kapatma stratejileri */
typedef enum {
    SHUTDOWN_IMMEDIATE = 0, /* Bekleyen görevleri iptal et, aktif işler bitince çık */
    SHUTDOWN_GRACEFUL  = 1  /* Kuyruktaki tüm görevleri tamamla ve çık */
} shutdown_mode_t;

/* Dış dünyadan gizlenen (opaque) Thread Pool yapısı */
typedef struct threadpool threadpool_t;

/* İşçi thread'lerin çalıştıracağı görev fonksiyonu imzası */
typedef void (*task_fn)(void *arg);

/* Belirtilen sayıda işçi thread ve kuyruk kapasitesiyle yeni havuz oluşturur */
threadpool_t *threadpool_create(size_t num_threads, size_t max_queue_size);

/* Görevi gecikmesiz (anında çalışacak şekilde) kuyruğa ekler */
int threadpool_submit(threadpool_t *pool, task_fn fn, void *arg);

/* Görevi delay_ms milisaniye sonra çalışacak şekilde zamanlayıcı kuyruğuna ekler */
int threadpool_schedule(threadpool_t *pool, task_fn fn, void *arg, uint64_t delay_ms);

/* Kuyruktaki ve aktif olarak çalışan tüm görevler bitene kadar çağıran thread'i bekletir */
void threadpool_wait(threadpool_t *pool);

/* İşçi thread'leri güvenli biçimde sonlandırır ve ayrılan tüm belleği serbest bırakır */
int threadpool_destroy(threadpool_t *pool, shutdown_mode_t mode);

#ifdef __cplusplus
}
#endif

#endif /* THREADPOOL_H */
