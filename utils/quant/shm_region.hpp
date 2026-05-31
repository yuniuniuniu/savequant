// POSIX shared-memory region with optional huge-page backing.
//
// The legacy utils/IPCLockFreeQueue.hpp used System V shmget(), which has
// awkward keys, no cleanup-on-exit, and cannot be huge-page backed
// without root. shm_open + mmap is the modern alternative: file-system
// namespaced, supports MAP_HUGETLB (Linux), and integrates cleanly with
// /dev/shm bandwidth tooling.
//
// The class is move-only and owns the unlink lifecycle when it created
// the region. It is not multi-threaded itself; instead, any quant::
// queue or ring buffer can be placement-newed into address() to obtain
// a cross-process lock-free channel.

#pragma once

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstddef>
#include <cstring>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>

namespace quant {

class ShmRegion
{
public:
    enum class Mode
    {
        Create,        // O_CREAT | O_EXCL  (fail if exists)
        CreateOrOpen,  // O_CREAT           (create if missing, attach if exists)
        Open,          // 0                 (must already exist)
    };

    ShmRegion(std::string name, std::size_t requested_size, Mode mode, bool huge_pages = false)
        : m_name(std::move(name)),
          m_size(round_up_to_page(requested_size)),
          m_mode(mode)
    {
        if (requested_size == 0)
        {
            throw std::invalid_argument("ShmRegion: size must be non-zero");
        }
        if (m_name.empty() || m_name.front() != '/')
        {
            throw std::invalid_argument(
                "ShmRegion: POSIX name must start with '/' and contain no other slashes");
        }

        // Strategy: for any mode that may create (Create / CreateOrOpen) we
        // first try O_CREAT|O_EXCL so we know unambiguously whether we are
        // the creator (and therefore the right party to ftruncate). On
        // EEXIST, CreateOrOpen falls back to plain open; Create propagates.
        const mode_t perm = S_IRUSR | S_IWUSR | S_IRGRP | S_IWGRP;

        if (mode == Mode::Create || mode == Mode::CreateOrOpen)
        {
            m_fd = ::shm_open(m_name.c_str(), O_RDWR | O_CREAT | O_EXCL, perm);
            if (m_fd >= 0)
            {
                m_owner = true;
            }
            else if (errno == EEXIST && mode == Mode::CreateOrOpen)
            {
                m_fd = ::shm_open(m_name.c_str(), O_RDWR, perm);
                if (m_fd < 0)
                {
                    throw std::system_error(errno, std::generic_category(),
                                            "shm_open(" + m_name + ") failed");
                }
                m_owner = false;
            }
            else
            {
                throw std::system_error(errno, std::generic_category(),
                                        "shm_open(" + m_name + ") failed");
            }
        }
        else
        {
            m_fd = ::shm_open(m_name.c_str(), O_RDWR, perm);
            if (m_fd < 0)
            {
                throw std::system_error(errno, std::generic_category(),
                                        "shm_open(" + m_name + ") failed");
            }
            m_owner = false;
        }

        // Sizing: only the creator should call ftruncate. Attachers trust
        // the existing size and just fstat to confirm it matches.
        if (m_owner)
        {
            if (::ftruncate(m_fd, static_cast<off_t>(m_size)) != 0)
            {
                const int err = errno;
                ::close(m_fd);
                ::shm_unlink(m_name.c_str());
                throw std::system_error(err, std::generic_category(),
                                        "ftruncate(" + m_name + ") failed");
            }
        }
        else
        {
            struct ::stat st {};
            if (::fstat(m_fd, &st) != 0)
            {
                const int err = errno;
                ::close(m_fd);
                throw std::system_error(err, std::generic_category(),
                                        "fstat(" + m_name + ") failed");
            }
            if (static_cast<std::size_t>(st.st_size) < m_size)
            {
                ::close(m_fd);
                throw std::runtime_error("ShmRegion: existing region too small on " +
                                         m_name);
            }
            // Use the actual on-disk size for mmap so consumers can attach
            // to a region that was rounded up to a page boundary.
            m_size = static_cast<std::size_t>(st.st_size);
        }

        int mflags = MAP_SHARED;
#ifdef MAP_HUGETLB
        if (huge_pages)
        {
            mflags |= MAP_HUGETLB;
        }
#else
        (void) huge_pages;  // platform does not advertise huge pages
#endif
        m_addr = ::mmap(nullptr, m_size, PROT_READ | PROT_WRITE, mflags, m_fd, 0);
        if (m_addr == MAP_FAILED)
        {
            const int err = errno;
            ::close(m_fd);
            if (m_owner)
            {
                ::shm_unlink(m_name.c_str());
            }
            throw std::system_error(err, std::generic_category(),
                                    "mmap(" + m_name + ") failed");
        }

        // The fd is no longer needed after mmap.
        ::close(m_fd);
        m_fd = -1;
    }

    ~ShmRegion()
    {
        if (m_addr != nullptr && m_addr != MAP_FAILED)
        {
            ::munmap(m_addr, m_size);
        }
        if (m_owner && !m_name.empty())
        {
            ::shm_unlink(m_name.c_str());
        }
    }

    ShmRegion(const ShmRegion&)            = delete;
    ShmRegion& operator=(const ShmRegion&) = delete;

    ShmRegion(ShmRegion&& other) noexcept
        : m_name(std::move(other.m_name)),
          m_size(other.m_size),
          m_addr(other.m_addr),
          m_fd(other.m_fd),
          m_owner(other.m_owner),
          m_mode(other.m_mode)
    {
        other.m_addr  = nullptr;
        other.m_owner = false;
        other.m_size  = 0;
        other.m_fd    = -1;
    }

    ShmRegion& operator=(ShmRegion&& other) noexcept
    {
        if (this != &other)
        {
            this->~ShmRegion();
            new (this) ShmRegion(std::move(other));
        }
        return *this;
    }

    [[nodiscard]] void*       address() const noexcept { return m_addr; }
    [[nodiscard]] std::size_t size() const noexcept { return m_size; }
    [[nodiscard]] bool        is_owner() const noexcept { return m_owner; }
    [[nodiscard]] const std::string& name() const noexcept { return m_name; }

    // Drop ownership without unlinking. Useful when the caller wants the
    // region to outlive this object (e.g. handed off to a child process).
    void release_ownership() noexcept { m_owner = false; }

    // Static helper: remove a leaked region (matches `rm /dev/shm/<name>`).
    static void unlink(const std::string& name) noexcept { ::shm_unlink(name.c_str()); }

private:
    static std::size_t round_up_to_page(std::size_t n)
    {
        const auto page = static_cast<std::size_t>(::sysconf(_SC_PAGESIZE));
        if (page == 0)
        {
            return n;
        }
        return (n + page - 1) & ~(page - 1);
    }

    std::string m_name;
    std::size_t m_size{0};
    void*       m_addr{nullptr};
    int         m_fd{-1};
    bool        m_owner{false};
    Mode        m_mode{Mode::Open};
};

}  // namespace quant
