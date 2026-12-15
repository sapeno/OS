#ifndef ALLOCATOR_H
#define ALLOCATOR_H

#include <stddef.h>

typedef struct Allocator Allocator;

Allocator* createMemAlloc(void *realMemory, size_t memory_sz);

void *alloc(Allocator *allocator, size_t block_sz);

void* free_mem(Allocator *allocator, void *block);

size_t get_used_memory(Allocator *allocator);

size_t get_pul_sz(Allocator *allocator);
#endif