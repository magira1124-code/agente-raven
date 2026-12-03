// ============================================================================
// NIRVEN LABS DEEP TECH - SOVEREIGN SILICON RUNTIME GOVERNOR
// Module: HardwareMemoryGovernor.hpp
// Specification: Medicion dinamica de hardware y presupuesto adaptativo (<= 50% RAM libre)
// Architecture: ISO C++20 Puro | Cero Dependencias Externas | Win32 / POSIX
// ============================================================================

#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>

#if defined(_WIN32)
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <windows.h>
#else
    #include <fcntl.h>
    #include <sys/mman.h>
    #include <sys/stat.h>
    #include <sys/sysinfo.h>
    #include <unistd.h>
#endif

namespace Raven::Hardware {

constexpr uint64_t ONE_KB = 1024ULL;
constexpr uint64_t ONE_MB = 1024ULL * 1024ULL;
constexpr uint64_t ONE_GB = 1024ULL * 1024ULL * 1024ULL;

/**
 * Tier of workload complexity determining how aggressively Raven caches binaries and scratch memory.
 */
enum class ProblemTier : uint8_t {
    TIER_0_REFLEX         = 0, // Lookup O(1), regla determinista puntual
    TIER_1_RETRIEVAL      = 1, // Busqueda documental, auditoria ligera
    TIER_2_SYNTHESIS      = 2, // Generacion AST + modelo secuencial .bin (RVLM + OracleDecoder)
    TIER_3_DEEP_REASONING = 3  // Contexto largo, compilacion/busqueda profunda o carga masiva
};

inline const char* tier_name(ProblemTier tier) noexcept {
    switch (tier) {
        case ProblemTier::TIER_0_REFLEX:         return "TIER_0_REFLEX";
        case ProblemTier::TIER_1_RETRIEVAL:      return "TIER_1_RETRIEVAL";
        case ProblemTier::TIER_2_SYNTHESIS:      return "TIER_2_SYNTHESIS";
        case ProblemTier::TIER_3_DEEP_REASONING: return "TIER_3_DEEP_REASONING";
    }
    return "TIER_0_REFLEX";
}

/**
 * Memory loading strategy chosen after comparing workload needs against 50% available physical RAM.
 */
enum class LoadPolicy : uint8_t {
    MINIMAL_REFLEX_RAM = 0, // Mantener huella minima sin prefetches pesados
    EAGER_PREFETCH_RAM = 1, // Hay presupuesto holgado (<= 50% libre): prefetch de tablas calientes en RAM
    MMAP_DEMAND_PAGED  = 2, // Mapeo zero-copy en disco; SO pagina bajo demanda dentro del tope
    DEGRADED_LOW_RAM   = 3  // RAM ajustada: degradado de Tier y arena acotada al 50% libre
};

inline const char* policy_name(LoadPolicy policy) noexcept {
    switch (policy) {
        case LoadPolicy::MINIMAL_REFLEX_RAM: return "MINIMAL_REFLEX_RAM";
        case LoadPolicy::EAGER_PREFETCH_RAM: return "EAGER_PREFETCH_RAM";
        case LoadPolicy::MMAP_DEMAND_PAGED:  return "MMAP_DEMAND_PAGED";
        case LoadPolicy::DEGRADED_LOW_RAM:   return "DEGRADED_LOW_RAM";
    }
    return "MINIMAL_REFLEX_RAM";
}

/**
 * Instantaneous physical host capability snapshot obtained directly from the OS kernel.
 */
struct SystemHardwareSnapshot {
    uint64_t total_phys_bytes{0};
    uint64_t avail_phys_bytes{0};
    uint64_t total_virtual_bytes{0};
    uint64_t avail_virtual_bytes{0};
    uint32_t memory_load_pct{0};
    uint32_t logical_cores{1};
    uint32_t page_size_bytes{4096};
    bool has_avx2{false};

    [[nodiscard]] uint64_t half_avail_phys_bytes() const noexcept {
        return avail_phys_bytes / 2ULL;
    }

    /**
     * Queries Windows/POSIX kernel directly for current physical RAM, page size, cores, and AVX2 ISA.
     */
    static SystemHardwareSnapshot probe_live() noexcept {
        SystemHardwareSnapshot snap{};
        unsigned int hw = std::thread::hardware_concurrency();
        snap.logical_cores = hw > 0 ? hw : 1U;

#if defined(__GNUC__) || defined(__clang__)
    #if defined(__x86_64__) || defined(_M_X64)
        snap.has_avx2 = __builtin_cpu_supports("avx2");
    #endif
#elif defined(__AVX2__)
        snap.has_avx2 = true;
#endif

#if defined(_WIN32)
        MEMORYSTATUSEX ms{};
        ms.dwLength = sizeof(ms);
        if (GlobalMemoryStatusEx(&ms)) {
            snap.total_phys_bytes = static_cast<uint64_t>(ms.ullTotalPhys);
            snap.avail_phys_bytes = static_cast<uint64_t>(ms.ullAvailPhys);
            snap.total_virtual_bytes = static_cast<uint64_t>(ms.ullTotalVirtual);
            snap.avail_virtual_bytes = static_cast<uint64_t>(ms.ullAvailVirtual);
            snap.memory_load_pct = static_cast<uint32_t>(ms.dwMemoryLoad);
        }
        SYSTEM_INFO si{};
        GetSystemInfo(&si);
        if (si.dwPageSize > 0) snap.page_size_bytes = static_cast<uint32_t>(si.dwPageSize);
        if (si.dwNumberOfProcessors > 0) snap.logical_cores = static_cast<uint32_t>(si.dwNumberOfProcessors);
#else
        struct sysinfo info {};
        if (sysinfo(&info) == 0) {
            const uint64_t unit = info.mem_unit > 0 ? static_cast<uint64_t>(info.mem_unit) : 1ULL;
            snap.total_phys_bytes = static_cast<uint64_t>(info.totalram) * unit;
            snap.avail_phys_bytes = static_cast<uint64_t>(info.freeram + info.bufferram) * unit;
            if (snap.total_phys_bytes > 0) {
                snap.memory_load_pct = static_cast<uint32_t>(
                    ((snap.total_phys_bytes - std::min(snap.avail_phys_bytes, snap.total_phys_bytes)) * 100ULL) /
                    snap.total_phys_bytes);
            }
        }
        long pg = sysconf(_SC_PAGESIZE);
        if (pg > 0) snap.page_size_bytes = static_cast<uint32_t>(pg);
#endif
        return snap;
    }
};

/**
 * Workload requirements supplied before planning RAM and thread allocation.
 */
struct WorkloadRequest {
    ProblemTier requested_tier{ProblemTier::TIER_2_SYNTHESIS};
    uint64_t prompt_bytes{0};
    uint64_t primary_bin_bytes{0};
    uint64_t aux_bin_bytes{0};
    uint64_t min_scratch_bytes{4ULL * ONE_MB};
    uint64_t ideal_scratch_bytes{64ULL * ONE_MB};
    uint32_t max_threads{0}; // 0 = seleccionar segun hardware
};

/**
 * Concrete resource plan bounded strictly by floor(avail_phys_bytes / 2).
 */
struct AllocationPlan {
    ProblemTier requested_tier{ProblemTier::TIER_0_REFLEX};
    ProblemTier effective_tier{ProblemTier::TIER_0_REFLEX};
    LoadPolicy policy{LoadPolicy::MINIMAL_REFLEX_RAM};

    uint64_t total_phys_bytes{0};
    uint64_t avail_phys_bytes{0};
    uint64_t hard_cap_bytes{0};         // Invariante estricto: avail_phys_bytes / 2
    uint64_t primary_prefetch_bytes{0}; // Cuanto de primary_bin promover activamente a RAM
    uint64_t aux_prefetch_bytes{0};     // Cuanto de indices auxiliares promover
    uint64_t scratch_arena_bytes{0};    // Capacidad de Arena dinamica VirtualAlloc
    uint64_t total_budget_bytes{0};     // primary + aux + scratch <= hard_cap_bytes
    uint32_t recommended_threads{1};
    bool degraded{false};
    std::string rationale;
};

/**
 * Thread-safe accounting ledger preventing total Raven dynamic reservations from exceeding hard_cap_bytes.
 */
class MemoryBudgetLedger {
private:
    uint64_t hard_cap_bytes_{0};
    std::atomic<uint64_t> reserved_bytes_{0};
    std::atomic<uint64_t> peak_bytes_{0};

    void update_peak(uint64_t current) noexcept {
        uint64_t prev = peak_bytes_.load(std::memory_order_relaxed);
        while (current > prev && !peak_bytes_.compare_exchange_weak(prev, current, std::memory_order_relaxed)) {
        }
    }

public:
    explicit MemoryBudgetLedger(uint64_t hard_cap_bytes = 0) noexcept
        : hard_cap_bytes_(hard_cap_bytes) {}

    void reset_cap(uint64_t new_hard_cap_bytes) noexcept {
        hard_cap_bytes_ = new_hard_cap_bytes;
    }

    [[nodiscard]] bool try_reserve(uint64_t bytes) noexcept {
        uint64_t cur = reserved_bytes_.load(std::memory_order_relaxed);
        while (true) {
            if (bytes > hard_cap_bytes_ || cur > hard_cap_bytes_ - bytes) {
                return false;
            }
            const uint64_t next = cur + bytes;
            if (reserved_bytes_.compare_exchange_weak(cur, next, std::memory_order_acq_rel, std::memory_order_relaxed)) {
                update_peak(next);
                return true;
            }
        }
    }

    void release(uint64_t bytes) noexcept {
        uint64_t cur = reserved_bytes_.load(std::memory_order_relaxed);
        while (true) {
            const uint64_t next = (bytes >= cur) ? 0ULL : (cur - bytes);
            if (reserved_bytes_.compare_exchange_weak(cur, next, std::memory_order_acq_rel, std::memory_order_relaxed)) {
                return;
            }
        }
    }

    [[nodiscard]] uint64_t hard_cap() const noexcept { return hard_cap_bytes_; }
    [[nodiscard]] uint64_t reserved() const noexcept { return reserved_bytes_.load(std::memory_order_acquire); }
    [[nodiscard]] uint64_t remaining() const noexcept {
        const uint64_t r = reserved();
        return (r >= hard_cap_bytes_) ? 0ULL : (hard_cap_bytes_ - r);
    }
    [[nodiscard]] uint64_t peak() const noexcept { return peak_bytes_.load(std::memory_order_acquire); }
};

/**
 * Classifies workloads and computes dynamic RAM + thread plans bounded by 50% free physical RAM.
 */
class HardwareMemoryGovernor {
public:
    static ProblemTier classify_workload(uint64_t prompt_bytes,
                                         bool needs_generation,
                                         bool needs_retrieval,
                                         bool multi_file_or_deep) noexcept {
        if (!needs_generation && !needs_retrieval && prompt_bytes < 256ULL) {
            return ProblemTier::TIER_0_REFLEX;
        }
        if (multi_file_or_deep || prompt_bytes >= 4096ULL) {
            return ProblemTier::TIER_3_DEEP_REASONING;
        }
        if (needs_generation) {
            return ProblemTier::TIER_2_SYNTHESIS;
        }
        return ProblemTier::TIER_1_RETRIEVAL;
    }

    static AllocationPlan plan(const SystemHardwareSnapshot& snap, const WorkloadRequest& req) noexcept {
        AllocationPlan p{};
        p.requested_tier = req.requested_tier;
        p.effective_tier = req.requested_tier;
        p.total_phys_bytes = snap.total_phys_bytes;
        p.avail_phys_bytes = snap.avail_phys_bytes;
        p.hard_cap_bytes = snap.half_avail_phys_bytes();

        const uint32_t max_hw_cores = std::max(1U, snap.logical_cores);
        const uint32_t user_thread_cap = (req.max_threads > 0) ? std::min(req.max_threads, max_hw_cores) : max_hw_cores;

        const uint64_t min_scratch = std::min(req.min_scratch_bytes, p.hard_cap_bytes);
        const uint64_t ideal_scratch = std::max(min_scratch, req.ideal_scratch_bytes);

        if (req.requested_tier == ProblemTier::TIER_0_REFLEX) {
            // Modo reflejo no acapara RAM aunque el dispositivo tenga decenas de GB libres
            const uint64_t reflex_cap = std::min<uint64_t>(32ULL * ONE_MB, p.hard_cap_bytes);
            p.scratch_arena_bytes = std::min(std::max<uint64_t>(req.min_scratch_bytes, 4ULL * ONE_MB), reflex_cap);
            p.policy = LoadPolicy::MINIMAL_REFLEX_RAM;
            p.recommended_threads = 1U;
            p.total_budget_bytes = p.scratch_arena_bytes;
            p.rationale = "Reflex tier keeps minimal footprint regardless of surplus RAM.";
            return p;
        }

        // Calcular hilos segun tier y presion de memoria
        if (snap.memory_load_pct >= 88U || p.hard_cap_bytes < (64ULL * ONE_MB)) {
            p.recommended_threads = 1U;
        } else if (req.requested_tier == ProblemTier::TIER_3_DEEP_REASONING) {
            p.recommended_threads = std::max(1U, std::min(user_thread_cap, (max_hw_cores > 2U) ? (max_hw_cores - 2U) : max_hw_cores));
        } else if (req.requested_tier == ProblemTier::TIER_2_SYNTHESIS) {
            p.recommended_threads = std::max(1U, std::min(user_thread_cap, std::max(2U, max_hw_cores / 2U)));
        } else {
            p.recommended_threads = std::max(1U, std::min(user_thread_cap, 2U));
        }

        // 1. Verificar si primary + aux + ideal_scratch caben comodamente en <= 50% libre
        const uint64_t ideal_total = req.primary_bin_bytes + req.aux_bin_bytes + ideal_scratch;
        if (ideal_total <= p.hard_cap_bytes) {
            p.primary_prefetch_bytes = req.primary_bin_bytes;
            p.aux_prefetch_bytes = req.aux_bin_bytes;
            p.scratch_arena_bytes = ideal_scratch;
            p.total_budget_bytes = p.primary_prefetch_bytes + p.aux_prefetch_bytes + p.scratch_arena_bytes;
            p.policy = LoadPolicy::EAGER_PREFETCH_RAM;
            p.rationale = "Sufficient headroom inside 50% available RAM cap; full hot prefetch enabled.";
            return p;
        }

        // 2. Caben primary + scratch minimo si dejamos auxiliares paginados bajo demanda (mmap)
        const uint64_t primary_plus_min = req.primary_bin_bytes + min_scratch;
        if (primary_plus_min <= p.hard_cap_bytes) {
            p.primary_prefetch_bytes = req.primary_bin_bytes;
            const uint64_t rem = p.hard_cap_bytes - p.primary_prefetch_bytes;
            p.scratch_arena_bytes = std::min(ideal_scratch, rem);
            const uint64_t rem_after_scratch = (p.hard_cap_bytes > (p.primary_prefetch_bytes + p.scratch_arena_bytes))
                                               ? (p.hard_cap_bytes - p.primary_prefetch_bytes - p.scratch_arena_bytes)
                                               : 0ULL;
            p.aux_prefetch_bytes = std::min(req.aux_bin_bytes, rem_after_scratch);
            p.total_budget_bytes = p.primary_prefetch_bytes + p.aux_prefetch_bytes + p.scratch_arena_bytes;
            p.policy = LoadPolicy::MMAP_DEMAND_PAGED;
            if (req.requested_tier == ProblemTier::TIER_3_DEEP_REASONING && rem_after_scratch < req.aux_bin_bytes) {
                p.effective_tier = ProblemTier::TIER_2_SYNTHESIS;
                p.degraded = true;
                p.rationale = "Primary model fits inside 50% cap; auxiliary indices paged via mmap (tier stepped down to TIER_2).";
            } else {
                p.rationale = "Primary model prefetched; auxiliary indices mmap demand-paged inside 50% cap.";
            }
            return p;
        }

        // 3. RAM restringida: incluso primary_bin_bytes supera el 50% libre -> mmap puro + degradacion de tier
        p.degraded = (req.requested_tier > ProblemTier::TIER_1_RETRIEVAL);
        p.effective_tier = (p.hard_cap_bytes >= (16ULL * ONE_MB) && req.requested_tier >= ProblemTier::TIER_2_SYNTHESIS)
                           ? ProblemTier::TIER_1_RETRIEVAL
                           : ProblemTier::TIER_0_REFLEX;
        p.policy = LoadPolicy::DEGRADED_LOW_RAM;
        p.scratch_arena_bytes = std::min(min_scratch, p.hard_cap_bytes / 2ULL);
        const uint64_t rem_for_mmap_hint = (p.hard_cap_bytes > p.scratch_arena_bytes)
                                         ? (p.hard_cap_bytes - p.scratch_arena_bytes)
                                         : 0ULL;
        p.primary_prefetch_bytes = std::min(req.primary_bin_bytes, rem_for_mmap_hint);
        p.aux_prefetch_bytes = 0ULL;
        p.total_budget_bytes = p.primary_prefetch_bytes + p.scratch_arena_bytes;
        p.rationale = "Tight available RAM: degraded tier + strict mmap demand-paging under 50% free RAM cap.";
        return p;
    }

    static AllocationPlan plan_live(const WorkloadRequest& req) noexcept {
        return plan(SystemHardwareSnapshot::probe_live(), req);
    }
};

/**
 * Dynamic OS-page-backed contiguous arena aligned to 64-byte cache lines, governed by MemoryBudgetLedger.
 */
class DynamicBudgetArena {
private:
    MemoryBudgetLedger* ledger_{nullptr};
    uint8_t* base_{nullptr};
    uint64_t capacity_{0};
    uint64_t offset_{0};

    static uint64_t align_up(uint64_t v, uint64_t a) noexcept {
        return (v + (a - 1ULL)) & ~(a - 1ULL);
    }

public:
    DynamicBudgetArena() noexcept = default;
    ~DynamicBudgetArena() noexcept { release(); }

    DynamicBudgetArena(const DynamicBudgetArena&) = delete;
    DynamicBudgetArena& operator=(const DynamicBudgetArena&) = delete;

    bool init(MemoryBudgetLedger& ledger, uint64_t requested_bytes) noexcept {
        release();
        if (requested_bytes == 0ULL) return false;
        const uint64_t aligned_cap = align_up(requested_bytes, 4096ULL);
        if (!ledger.try_reserve(aligned_cap)) {
            return false;
        }
#if defined(_WIN32)
        void* mem = VirtualAlloc(nullptr, static_cast<SIZE_T>(aligned_cap), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
#else
        void* mem = std::aligned_alloc(64, aligned_cap);
#endif
        if (!mem) {
            ledger.release(aligned_cap);
            return false;
        }
        ledger_ = &ledger;
        base_ = static_cast<uint8_t*>(mem);
        capacity_ = aligned_cap;
        offset_ = 0ULL;
        return true;
    }

    void* allocate(uint64_t bytes, uint64_t alignment = 64ULL) noexcept {
        if (!base_ || bytes == 0ULL) return nullptr;
        const uint64_t aligned_off = align_up(offset_, alignment);
        if (aligned_off > capacity_ || bytes > capacity_ - aligned_off) {
            return nullptr;
        }
        void* ptr = base_ + aligned_off;
        offset_ = aligned_off + bytes;
        return ptr;
    }

    template <typename T>
    T* alloc_array(size_t count, size_t alignment = alignof(T)) noexcept {
        if (count == 0) return nullptr;
        void* p = allocate(static_cast<uint64_t>(count) * sizeof(T), std::max<uint64_t>(alignment, 64ULL));
        return static_cast<T*>(p);
    }

    void reset() noexcept {
        offset_ = 0ULL;
    }

    void release() noexcept {
        if (base_) {
#if defined(_WIN32)
            VirtualFree(base_, 0, MEM_RELEASE);
#else
            std::free(base_);
#endif
            base_ = nullptr;
        }
        if (ledger_ && capacity_ > 0ULL) {
            ledger_->release(capacity_);
        }
        ledger_ = nullptr;
        capacity_ = 0ULL;
        offset_ = 0ULL;
    }

    [[nodiscard]] uint64_t capacity() const noexcept { return capacity_; }
    [[nodiscard]] uint64_t used() const noexcept { return offset_; }
    [[nodiscard]] bool is_open() const noexcept { return base_ != nullptr; }
};

/**
 * Zero-copy read-only OS file mapping with budget-aware page prefetching.
 */
class MappedReadOnlyBin {
private:
#if defined(_WIN32)
    HANDLE hFile_{INVALID_HANDLE_VALUE};
    HANDLE hMap_{nullptr};
#else
    int fd_{-1};
#endif
    const uint8_t* view_{nullptr};
    uint64_t size_{0};

public:
    MappedReadOnlyBin() noexcept = default;
    ~MappedReadOnlyBin() noexcept { close(); }

    MappedReadOnlyBin(const MappedReadOnlyBin&) = delete;
    MappedReadOnlyBin& operator=(const MappedReadOnlyBin&) = delete;

    bool open(const std::string& path_utf8) noexcept {
        close();
#if defined(_WIN32)
        int wlen = MultiByteToWideChar(CP_UTF8, 0, path_utf8.c_str(), -1, nullptr, 0);
        if (wlen <= 0) return false;
        std::wstring wpath(static_cast<size_t>(wlen), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, path_utf8.c_str(), -1, wpath.data(), wlen);

        hFile_ = CreateFileW(wpath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (hFile_ == INVALID_HANDLE_VALUE) return false;

        LARGE_INTEGER fsize{};
        if (!GetFileSizeEx(hFile_, &fsize) || fsize.QuadPart <= 0) {
            close();
            return false;
        }
        size_ = static_cast<uint64_t>(fsize.QuadPart);

        hMap_ = CreateFileMappingW(hFile_, nullptr, PAGE_READONLY, 0, 0, nullptr);
        if (!hMap_) {
            close();
            return false;
        }

        void* ptr = MapViewOfFile(hMap_, FILE_MAP_READ, 0, 0, 0);
        if (!ptr) {
            close();
            return false;
        }
        view_ = static_cast<const uint8_t*>(ptr);
        return true;
#else
        fd_ = ::open(path_utf8.c_str(), O_RDONLY);
        if (fd_ < 0) return false;
        struct stat st {};
        if (fstat(fd_, &st) != 0 || st.st_size <= 0) {
            close();
            return false;
        }
        size_ = static_cast<uint64_t>(st.st_size);
        void* ptr = ::mmap(nullptr, size_, PROT_READ, MAP_PRIVATE, fd_, 0);
        if (ptr == MAP_FAILED) {
            close();
            return false;
        }
        view_ = static_cast<const uint8_t*>(ptr);
        return true;
#endif
    }

    /**
     * Hints OS kernel to warm up up to max_prefetch_bytes into RAM without exceeding the governor budget.
     */
    bool prefetch_hint(uint64_t max_prefetch_bytes) const noexcept {
        if (!view_ || size_ == 0ULL || max_prefetch_bytes == 0ULL) return false;
        const uint64_t target = std::min(size_, max_prefetch_bytes);
#if defined(_WIN32)
        struct LocalWin32MemoryRangeEntry {
            PVOID VirtualAddress;
            SIZE_T NumberOfBytes;
        };
        using PrefetchFn = BOOL(WINAPI*)(HANDLE, ULONG_PTR, LocalWin32MemoryRangeEntry*, ULONG);
        HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
        if (!k32) return false;
        auto fn = reinterpret_cast<PrefetchFn>(reinterpret_cast<void*>(GetProcAddress(k32, "PrefetchVirtualMemory")));
        if (!fn) return false;
        LocalWin32MemoryRangeEntry range{const_cast<uint8_t*>(view_), static_cast<SIZE_T>(target)};
        return fn(GetCurrentProcess(), 1, &range, 0) != 0;
#else
        return ::madvise(const_cast<uint8_t*>(view_), static_cast<size_t>(target), MADV_WILLNEED) == 0;
#endif
    }

    void close() noexcept {
#if defined(_WIN32)
        if (view_) {
            UnmapViewOfFile(view_);
            view_ = nullptr;
        }
        if (hMap_) {
            CloseHandle(hMap_);
            hMap_ = nullptr;
        }
        if (hFile_ != INVALID_HANDLE_VALUE) {
            CloseHandle(hFile_);
            hFile_ = INVALID_HANDLE_VALUE;
        }
#else
        if (view_ && size_ > 0) {
            ::munmap(const_cast<uint8_t*>(view_), static_cast<size_t>(size_));
            view_ = nullptr;
        }
        if (fd_ >= 0) {
            ::close(fd_);
            fd_ = -1;
        }
#endif
        size_ = 0ULL;
    }

    [[nodiscard]] const uint8_t* data() const noexcept { return view_; }
    [[nodiscard]] uint64_t size() const noexcept { return size_; }
    [[nodiscard]] bool is_open() const noexcept { return view_ != nullptr; }
};

} // namespace Raven::Hardware
