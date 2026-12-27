#pragma once
#include <cstdlib>
inline void* memalign(size_t a, size_t n) { void* p; return posix_memalign(&p, a, n) ? nullptr : p; }
