#include "allocator.h"
#include <stdint.h>

#define PAGE_SIZE 4096
#define PAGE_SHIFT 12
#define MIN_BLOCKSHIFT 3
#define MAX_BLOCKSHIFT 11
#define MAX_BUCKETS (MAX_BLOCKSHIFT - MIN_BLOCKSHIFT + 1)

#define PAGE_BUSY -999999


struct Allocator {
    void *base_addr;
    size_t total_pages;
    size_t used_memory; 
    size_t max_small_sz;
    void* kmemlist[MAX_BUCKETS];
    int32_t* kmemsize;
};

static inline int get_bucket_idx(size_t size) {
    if (size <= ((size_t)1 << MIN_BLOCKSHIFT)) return 0;
    int shift = 64 - __builtin_clzll(size - 1);
    return shift - MIN_BLOCKSHIFT;
}

Allocator* createMemAlloc(void *realMemory, size_t memory_sz) {
    if (realMemory == NULL) return NULL;

    uintptr_t start = (uintptr_t)realMemory;
    uintptr_t end = start + memory_sz;

    if (start + sizeof(Allocator) >= end) return NULL;
    Allocator* allocator = (Allocator*)start;

    uintptr_t meta_start = (start + sizeof(Allocator) + 7) & ~(uintptr_t)7;
    if (meta_start >= end) return NULL;
    
    size_t remainig = end - meta_start;
    size_t approx_pages = remainig / (PAGE_SIZE + sizeof(int32_t));
    if (approx_pages == 0) return NULL;

    uintptr_t pool_start = (meta_start + approx_pages * sizeof(int32_t) + (PAGE_SIZE - 1)) & ~(uintptr_t)(PAGE_SIZE - 1);
    if (pool_start == 0) return NULL;

    size_t actual_pages = (end - pool_start) >> PAGE_SHIFT;
    if (actual_pages == 0) return NULL;

    allocator->base_addr = (void*)pool_start;
    allocator->total_pages = actual_pages;
    allocator->used_memory = 0;
    allocator->max_small_sz = PAGE_SIZE >> 1;
    allocator->kmemsize = (uint32_t*)meta_start;

    for (int i = 0; i < MAX_BUCKETS; i++) {
        allocator->kmemlist[i] = NULL;
    }
    for (size_t i = 0; i < actual_pages; i++) {
        allocator->kmemsize[i] = 0;
    }


    return allocator;
}

void* alloc(Allocator *allocator, size_t block_sz) {
    if (allocator == NULL || block_sz == 0) return NULL;

    if (block_sz <= allocator->max_small_sz) {
        int buc = get_bucket_idx(block_sz);
        size_t actual_block_sz = (size_t)1 << (buc + MIN_BLOCKSHIFT);

        if (allocator->kmemlist[buc] == NULL) {
            size_t free_pg = allocator->total_pages;
            for (size_t i = 0; i < allocator->total_pages; i++) {
                if (allocator->kmemsize[i] == 0){
                    free_pg = i;
                    break;
                }
            }

            if (free_pg == allocator->total_pages) return NULL;
            
            allocator->kmemsize[free_pg] = buc + 1;

            uintptr_t page_start = (uintptr_t)allocator->base_addr + (free_pg << PAGE_SHIFT);
            size_t block_count = PAGE_SIZE / actual_block_sz;

            for (size_t i = 0; i < block_count; i++) {
                void *cur = (void*)(page_start + i * actual_block_sz);
                void *next = (void*)(page_start + (i + 1) * actual_block_sz);
                *(void**)cur = next;
            }

            void *last = (void*)(page_start + (block_count - 1) * actual_block_sz);
            *(void**)last = NULL;

            allocator->kmemlist[buc] = (void*)page_start;
        }

        void* ptr = allocator->kmemlist[buc];
        allocator->kmemlist[buc] = *(void**)ptr;

        allocator->used_memory += actual_block_sz;

        return ptr;
    }

    size_t pages_needed = (block_sz + PAGE_SIZE - 1) >> PAGE_SHIFT;

    size_t consecutive = 0;
    size_t start_pg = allocator->total_pages;

    for (size_t i = 0; i < allocator->total_pages; i++) {
        if (allocator->kmemsize[i] == 0) {
            if (consecutive == 0) start_pg = i;   
            consecutive++;
            if (consecutive == pages_needed) break;
        } else consecutive = 0;
    }

    if (consecutive < pages_needed) return NULL;

    allocator->kmemsize[start_pg] = -(uint32_t)pages_needed;
    for (size_t i = 1; i < pages_needed; i++) {
        allocator->kmemsize[start_pg + i] = PAGE_BUSY;
    }

    allocator->used_memory += pages_needed << PAGE_SHIFT;

    return (void*)((uintptr_t)allocator->base_addr + (start_pg << PAGE_SHIFT));
}

void *free_mem(Allocator *allocator, void *block) {
    if (allocator == NULL || block == NULL) return NULL;

    uintptr_t ptr_addr = (uintptr_t)block;
    uintptr_t pool_start = (uintptr_t)allocator->base_addr;
    uintptr_t pool_end = pool_start + (allocator->total_pages << PAGE_SHIFT);
    if (ptr_addr < pool_start || ptr_addr > pool_end) return NULL;

    size_t page_idx = (ptr_addr - pool_start) >> PAGE_SHIFT;
    int32_t info = allocator->kmemsize[page_idx];

    if (info > 0) {
        int buc =  info - 1;
        size_t actual_block_sz = (size_t)1 << (buc + MIN_BLOCKSHIFT);

        *(void**)block = allocator->kmemlist[buc];
        allocator->kmemlist[buc] = block;

        allocator->used_memory -= actual_block_sz;

        return NULL;
    }

    if (info < 0 && info > PAGE_BUSY) {
        size_t pages_to_free = (size_t)(-info);
        for (size_t i = 0; i < pages_to_free; i++) {
            allocator->kmemsize[page_idx + 1] = 0;
        }
        allocator->used_memory -= pages_to_free << PAGE_SHIFT;
    }

    return NULL;
}

size_t get_used_memory(Allocator *allocator) {
    return allocator ? allocator->used_memory : 0;
}

size_t get_pul_sz(Allocator *allocator) {
    return allocator ? (allocator->total_pages << PAGE_SHIFT) : 0;
}