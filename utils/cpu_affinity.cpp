#include "quant/cpu_affinity.hpp"

#include <pthread.h>
#include <unistd.h>

#include <charconv>
#include <cstring>
#include <sstream>
#include <stdexcept>
#include <string>

#if defined(__linux__)
    #include <sched.h>
#elif defined(__APPLE__)
    #include <mach/mach.h>
    #include <mach/thread_act.h>
    #include <mach/thread_policy.h>
#endif

namespace quant {

namespace {

bool pin_pthread(::pthread_t handle, int core_id) noexcept
{
    if (core_id < 0)
    {
        return false;
    }
#if defined(__linux__)
    cpu_set_t set;
    CPU_ZERO(&set);
    CPU_SET(core_id, &set);
    return ::pthread_setaffinity_np(handle, sizeof(set), &set) == 0;
#elif defined(__APPLE__)
    thread_affinity_policy_data_t  policy{static_cast<integer_t>(core_id + 1)};
    thread_port_t                  port = ::pthread_mach_thread_np(handle);
    const kern_return_t            kr   = ::thread_policy_set(
        port, THREAD_AFFINITY_POLICY,
        reinterpret_cast<thread_policy_t>(&policy), THREAD_AFFINITY_POLICY_COUNT);
    return kr == KERN_SUCCESS;
#else
    (void) handle;
    (void) core_id;
    return false;
#endif
}

}  // namespace

bool pin_current_thread_to_core(int core_id) noexcept
{
    return pin_pthread(::pthread_self(), core_id);
}

bool pin_thread_to_core(std::thread& th, int core_id) noexcept
{
    return pin_pthread(th.native_handle(), core_id);
}

int online_cpu_count() noexcept
{
    const long n = ::sysconf(_SC_NPROCESSORS_ONLN);
    return n > 0 ? static_cast<int>(n) : 1;
}

std::vector<int> parse_core_list(const std::string& spec)
{
    std::vector<int> out;
    std::string      token;
    std::stringstream ss(spec);
    while (std::getline(ss, token, ','))
    {
        if (token.empty())
        {
            continue;
        }
        const auto dash = token.find('-');
        if (dash == std::string::npos)
        {
            int v = 0;
            const auto [_, ec] = std::from_chars(token.data(),
                                                 token.data() + token.size(), v);
            if (ec != std::errc{})
            {
                throw std::invalid_argument("parse_core_list: invalid token '" + token + "'");
            }
            out.push_back(v);
        }
        else
        {
            int lo = 0, hi = 0;
            std::from_chars(token.data(), token.data() + dash, lo);
            std::from_chars(token.data() + dash + 1, token.data() + token.size(), hi);
            if (lo > hi)
            {
                throw std::invalid_argument("parse_core_list: range '" + token + "' inverted");
            }
            for (int i = lo; i <= hi; ++i)
            {
                out.push_back(i);
            }
        }
    }
    return out;
}

}  // namespace quant
