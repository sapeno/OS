#include "allocator.h"
#include <stdint.h>

#define MIN_ORDER 5
#define MAX_ORDER 30
#define PAGE_SZ 4096
#define ALIGNMENT 32

typedef struct {
    uint8_t order;
    uint8_t is_free;
    uint8_t pad[6];
} BuddyHead;

typedef struct FreeLinks {
    struct FreeLinks* prev;
    struct FreeLinks *next;
} FreeLinks;

struct Allocator {
    void* base_addr;
    size_t total_size;
    size_t used_memory;
    int max_order;
    BuddyHead *free_lists[MAX_ORDER + 1];
};

static inline FreeLinks* get_links(BuddyHead *block) {
    return (FreeLinks*)((uintptr_t)block + sizeof(BuddyHead));
}

static inline void list_push(Allocator* allocator, int order, BuddyHead* block) {
    block->is_free = 1;
    block->order = (uint8_t)order;

    FreeLinks* links = get_links(block);
    links->prev = NULL;
    links->next = (allocator->free_lists[order] != NULL) ? get_links(allocator->free_lists[order]) : NULL;
    if (allocator->free_lists[order] != NULL)
        get_links(allocator->free_lists[order])->prev = links;
    allocator->free_lists[order] = block;
}

static inline void list_remove(Allocator* allocator, int order, BuddyHead* block) {
    FreeLinks* links = get_links(block);

    if (links->prev != NULL) {
        links->prev->next = links->next;
    } else {
        allocator->free_lists[order] = (links->next != NULL) ? (BuddyHead*)((uintptr_t)links->next - sizeof(BuddyHead)) : NULL;
    }

    if (links->next != NULL)
        links->next->prev = links->prev;
}


static inline int get_order(size_t total_needed) {
    if (total_needed <= ((size_t)1 << MIN_ORDER)) return MIN_ORDER;
    return 64 - __builtin_clzll(total_needed - 1);
}

Allocator *createMemAlloc(void *realMemory, size_t memory_sz) {
    if (realMemory == NULL) return NULL;

    uintptr_t start = (uintptr_t)realMemory;
    Allocator* allocator = (Allocator*)start;

    uintptr_t pool_start = (start + sizeof(Allocator) + (ALIGNMENT - 1)) & ~(uintptr_t)(ALIGNMENT - 1);
    if (pool_start >= start + memory_sz) return NULL;

    size_t available_size = (start + memory_sz) - pool_start;

    if (available_size < ((size_t)1 << MIN_ORDER)) return NULL;
    int max_ord = 63 - __builtin_clzll(available_size);
    if (max_ord > MAX_ORDER) max_ord = MAX_ORDER;

    allocator->base_addr = (void*)pool_start;
    allocator->total_size = (size_t)1 << max_ord;
    allocator->used_memory = 0;
    allocator->max_order = max_ord;

    for (int i  = 0; i <= MAX_ORDER; i++) {
        allocator->free_lists[i] = NULL;
    }

    list_push(allocator, allocator->max_order, (BuddyHead*)allocator->base_addr);

    return allocator;
}   


void *alloc(Allocator* allocator, size_t block_size) {
    if (allocator == NULL || block_size == 0) return NULL;

    size_t total_neded = block_size + sizeof(BuddyHead);
    int req_order = get_order(total_neded);
    if (req_order > allocator->max_order) return NULL;

    int cur_order = req_order;
    while (cur_order <= allocator->max_order && allocator->free_lists[cur_order] == NULL) {
        cur_order++;
    }

    if (cur_order > allocator->max_order) return NULL;

    BuddyHead* block = allocator->free_lists[cur_order];
    list_remove(allocator, cur_order, block);

    while (cur_order > req_order) {
        cur_order--;
        size_t half_sz = (size_t)1 << cur_order;
        BuddyHead* r_buddy = (BuddyHead*)((uintptr_t)block + half_sz);
        list_push(allocator, cur_order, r_buddy);
    }

    block->order = (uint8_t)req_order;
    block->is_free = 0;

    allocator->used_memory += ((size_t)1 << req_order);

    return (void*)((uintptr_t)block + (sizeof(BuddyHead)));
}

void* free_mem(Allocator *allocator, void *block) {
    if (allocator == NULL || block == NULL) return NULL;
    if ((uintptr_t)block <= (uintptr_t)allocator->base_addr || (uintptr_t)block >= (uintptr_t)allocator->base_addr + allocator->total_size) {
        return NULL;
    }

    BuddyHead* head = (BuddyHead*)((uintptr_t)block - sizeof(BuddyHead));

    if (head->is_free) return NULL;

    int order = head->order;
    allocator->used_memory -= ((size_t)1 << order);

    uintptr_t offset = (uintptr_t)head - (uintptr_t)allocator->base_addr;

    while (order < allocator->max_order) {
        size_t block_size = (size_t)1 << order;
        uintptr_t buddy_offset = offset ^ block_size;
        BuddyHead* buddy_block = (BuddyHead*)((uintptr_t)allocator->base_addr + buddy_offset);

        if (!buddy_block->is_free || buddy_block->order != order) break;

        list_remove(allocator, order, buddy_block);

        if (buddy_offset < offset) offset = buddy_offset;

        order++;
    }

    BuddyHead* final_block = (BuddyHead*)((uintptr_t)allocator->base_addr + offset);
    list_push(allocator, order, final_block);

    return NULL;
}

size_t get_used_memory(Allocator *allocator) {
    return allocator ? allocator->used_memory : 0;
}

size_t get_pul_sz(Allocator *allocator) {
    return allocator ? allocator->total_size : 0;
}