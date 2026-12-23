#pragma once

#include <atomic>
#include <chrono>
#include <cstdio>
#include <random>
#include <string>

namespace stms::util {

// Opaque identifier generator (run ids, execution ids). The random component
// only names records; it never influences simulation results, which depend
// solely on the configured seed.
inline std::string generate_id(const std::string& prefix) {
    static std::atomic<unsigned long long> counter{0};
    static thread_local std::mt19937_64 rng([] {
        std::random_device device;
        const auto now = static_cast<unsigned long long>(
            std::chrono::high_resolution_clock::now().time_since_epoch().count());
        return (static_cast<unsigned long long>(device()) << 32) ^ now;
    }());
    const unsigned long long value = rng();
    const unsigned long long seq = ++counter;
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "%s%08llx%04llx%03llx", prefix.c_str(),
                  value & 0xffffffffULL, (value >> 32) & 0xffffULL, seq & 0xfffULL);
    return buffer;
}

}  // namespace stms::util
