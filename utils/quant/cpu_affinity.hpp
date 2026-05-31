// Cross-platform CPU affinity helpers.
//
// On Linux pthread_setaffinity_np pins a thread to a specific logical
// core, which removes context-switch jitter and helps L1/L2 cache hit
// rates for HFT hot loops. macOS only offers thread_policy_set
// THREAD_AFFINITY_POLICY, which is advisory on Intel and a no-op on
// Apple Silicon, but we expose the same API so configuration files
// stay portable.

#pragma once

#include <thread>
#include <vector>

namespace quant {

// Pin the calling thread to a single logical core.
// Returns true if the OS reported success.
bool pin_current_thread_to_core(int core_id) noexcept;

// Pin a std::thread (must already be started) to a logical core.
bool pin_thread_to_core(std::thread& th, int core_id) noexcept;

// Number of online logical CPUs the process can see.
[[nodiscard]] int online_cpu_count() noexcept;

// Lookup helper: parse "1,3,5-7" style core lists from YAML configs.
[[nodiscard]] std::vector<int> parse_core_list(const std::string& spec);

}  // namespace quant
