// NIRVEN_SOVEREIGN_GENESIS_CORE﻿​‌​​‌‌‌​‍​‌​​‌​​‌‍​‌​‌​​‌​‍​‌​‌​‌‌​‍​‌​​​‌​‌‍​‌​​‌‌‌​‍​‌​​‌‌​​‍​‌​​​​​‌‍​‌​​​​‌​‍​‌​‌​​‌‌‍​​‌​‌‌​‌‍​‌​‌​​‌‌‍​‌​​‌‌‌‌‍​‌​‌​‌‌​‍​‌​​​‌​‌‍​‌​‌​​‌​‍​‌​​​‌​‌‍​‌​​‌​​‌‍​‌​​​‌‌‌‍​‌​​‌‌‌​‍​​‌​‌‌​‌‍​‌​​​‌‌‌‍​‌​​​‌​‌‍​‌​​‌‌‌​‍​‌​​​‌​‌‍​‌​‌​​‌‌‍​‌​​‌​​‌‍​‌​‌​​‌‌‍​​‌​‌‌​‌‍​​‌‌​​​​‍​‌‌‌‌​​​‍​​‌‌​‌​​‍​‌​​​‌​‌‍​​‌‌​‌​​‍​​‌‌‌​​‌‍​​‌‌​‌​‌‍​​‌‌​​‌​‍​​‌‌​‌​‌‍​​‌‌​‌‌​‍​​‌‌​‌​​‍​​‌‌​‌​‌‍​​‌‌​‌​​‍​‌​​​‌​‌‍﻿
// ============================================================================
// Module: ArenaAllocator.hpp
// Specification: O(1) Bump Pointer Allocator con Reseteo de 1 Ciclo de Reloj
// Architecture: C++20 | alignas(64) | Zero Heap Fragmentation
// Autor Principal & Creador: NirvenLabs
// Co-Diseñado por: Nirven Node Labs + Raven Local + Antigravity Co-Arquitecto
// Watermark: 0x4E495256454E
// ============================================================================

#pragma once

#include <cstddef>
#include <cstdint>
#include <new>
#include <utility>

namespace Raven::Core::Memory {

    template <size_t BufferSize>
    class SovereignArena {
    private:
        alignas(64) uint8_t buffer_[BufferSize];
        size_t offset_{0};

    public:
        SovereignArena() noexcept = default;
        ~SovereignArena() noexcept = default;

        SovereignArena(const SovereignArena&) = delete;
        SovereignArena& operator=(const SovereignArena&) = delete;

        void* allocate(size_t bytes, size_t alignment = 64) noexcept {
            const size_t aligned_offset = (offset_ + (alignment - 1)) & ~(alignment - 1);
            if (aligned_offset + bytes > BufferSize) {
                return nullptr; // Out of memory en Arena estática
            }
            void* ptr = &buffer_[aligned_offset];
            offset_ = aligned_offset + bytes;
            return ptr;
        }

        template <typename T, typename... Args>
        T* create(Args&&... args) noexcept {
            void* mem = allocate(sizeof(T), alignof(T));
            if (!mem) return nullptr;
            return new (mem) T(std::forward<Args>(args)...);
        }

        // Reseteo O(1) en 1 ciclo de reloj: reinicia el árbol de búsqueda para la siguiente partida
        void reset() noexcept {
            offset_ = 0;
        }

        [[nodiscard]] size_t bytes_allocated() const noexcept { return offset_; }
        [[nodiscard]] size_t total_capacity() const noexcept { return BufferSize; }
    };

} // namespace Raven::Core::Memory
