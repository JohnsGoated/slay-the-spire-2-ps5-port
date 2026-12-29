// See ps5native.cpp.
#pragma once
#include <stddef.h>
extern "C" const void* ps5native_api();                          // the table for the runtime property PS5_NATIVE_API (decimal)
int ps5native_protect(void* p, size_t size, int prot);            // 0 or an errno value; retries a refused change
extern void* (*ps5native_map)(void* hint, size_t size, int prot); // new pages, or null
extern int (*ps5native_protect_raw)(void* p, size_t size, int prot);
