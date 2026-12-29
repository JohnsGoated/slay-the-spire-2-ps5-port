// See clr_mem.cpp.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
extern "C" { void* clr_mmap(void*, size_t, int, int, int, off_t); int clr_munmap(void*, size_t); int clr_mprotect(void*, size_t, int); }
bool clr_mem_query(uintptr_t at, uintptr_t* start, intptr_t* size, int* isFree, int* prot);   // false: not in .NET's range
void* clr_mem_alloc(void* at, size_t size, int prot);                                       // at that address or null
void clr_mem_stats(size_t* now, size_t* most);
