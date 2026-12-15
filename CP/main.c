#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <time.h>
#include <sys/mman.h>
#include "allocator.h"

#define POOL_MEM_SIZE (64 * 1024 * 1024 + 65536)
#define OPERATIONS 50000

static inline uint64_t get_time_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

void run(const char* test_name, size_t* req_sizes, size_t count) {
    void* raw_mem = mmap(NULL, POOL_MEM_SIZE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);

    if (raw_mem == MAP_FAILED) {
        fprintf(stderr, "Ошиюка mmap\n");
        return;
    }

    Allocator *allocator = createMemAlloc(raw_mem, POOL_MEM_SIZE);
    if (!allocator) {
        fprintf(stderr, "Ошиюка инициализации аллокатора\n");
        munmap(raw_mem, POOL_MEM_SIZE);
        return;
    }

    void** ptrs = (void**)malloc(count * sizeof(void*));
    if (!ptrs) {
        fprintf(stderr, "Ошиюка выделения памяти\n");
        munmap(raw_mem, POOL_MEM_SIZE);
        return;
    }

    size_t total_req_bytes = 0;
    size_t succes_allocs = 0;

    uint64_t start_alloc = get_time_ns();
    for (size_t i = 0; i < count; i++) {
        ptrs[i] = alloc(allocator, req_sizes[i]);
        if (ptrs[i] != NULL) {
            *(volatile char*)ptrs[i] = 1;
            total_req_bytes += req_sizes[i];
            succes_allocs++;
        }
    }
    uint64_t end_alloc = get_time_ns();

    size_t real_used = get_used_memory(allocator);
    double util = (real_used > 0) ? ((double)total_req_bytes / (double)real_used * 100.0) : 0.0;

    uint64_t start_free = get_time_ns();
    for (size_t i = 0; i < count; i++) {
        if (ptrs[i] != NULL) {
            free_mem(allocator, ptrs[i]);
        }
    }
    uint64_t end_free = get_time_ns();

    double avg_alloc_ns = (succes_allocs > 0) ? (double)(end_alloc - start_alloc) / succes_allocs : 0.0;
    double avg_free_ns = (succes_allocs > 0) ? (double)(end_free - start_free) / succes_allocs : 0.0;


    printf("ИТОГИ: %s\n", test_name);
    printf("Успешные аллокация: %zu из %zu\n", succes_allocs, count);
    printf("Запрошено: %zu\n", total_req_bytes);
    printf("Сколько занял пул: %zu\n", real_used);
    printf("Фактор использования: %.2f%%\n", util);
    printf("Среднее вреям аллокации: %.2f\n", avg_alloc_ns);
    printf("Среднее время освобождения памяти: %.2f\n\n", avg_free_ns);

    free(ptrs);
    munmap(raw_mem, POOL_MEM_SIZE);

}
 
int main(void) {
    srand(42);
    
    size_t *sizes = (size_t*)malloc(OPERATIONS * sizeof(size_t));

    for (size_t i = 0; i < OPERATIONS; i++) {
        sizes[i] = 8 + (rand() % 249);
    }

    run("Маленькие блоки памяти (8 - 256 байт)", sizes, OPERATIONS);

    size_t mixed = 5000;
    for (size_t i = 0; i < mixed; i++) {
        if (rand() % 100 < 80) {
            sizes[i] = 16 + (rand() % 497);
        } else {
            sizes[i] = 4096 + rand() % 12289;
        }
    }

    run("Смешанные блоки паямяти {маленькие(до 512), большие(до 16 КБ)}", sizes, mixed);

    size_t powers[] = {32, 64, 128, 256, 512};
    for (size_t i = 0; i < OPERATIONS; i++) {
        sizes[i] = powers[rand() % 5] + 1;
    }
    run("Худший варик (2^k + 1 байт)", sizes, OPERATIONS);

    free(sizes);

    return 0;
}
