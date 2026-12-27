// Downloads over HTTPS, with certificates checked against Mozilla's list.
// Uses curl: the console's own HTTPS service is too old for today's servers.
#pragma once
#include <cstddef>
#include <cstdint>

namespace https {
typedef bool (*Write)(const void* data, size_t size, void* context); // false stops the download
// Hands the file on piece by piece. False when it didn't all arrive; `status` is the server's
// answer (404: no such file), or 0 without one. Stops soon after *stop becomes true.
bool get(const char* url, Write write, void* context, long& status, const volatile bool& stop);
}
