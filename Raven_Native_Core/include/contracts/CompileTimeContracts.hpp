// NIRVEN_SOVEREIGN_GENESIS_CORE﻿​‌​​‌‌‌​‍​‌​​‌​​‌‍​‌​‌​​‌​‍​‌​‌​‌‌​‍​‌​​​‌​‌‍​‌​​‌‌‌​‍​‌​​‌‌​​‍​‌​​​​​‌‍​‌​​​​‌​‍​‌​‌​​‌‌‍​​‌​‌‌​‌‍​‌​‌​​‌‌‍​‌​​‌‌‌‌‍​‌​‌​‌‌​‍​‌​​​‌​‌‍​‌​‌​​‌​‍​‌​​​‌​‌‍​‌​​‌​​‌‍​‌​​​‌‌‌‍​‌​​‌‌‌​‍​​‌​‌‌​‌‍​‌​​​‌‌‌‍​‌​​​‌​‌‍​‌​​‌‌‌​‍​‌​​​‌​‌‍​‌​‌​​‌‌‍​‌​​‌​​‌‍​‌​‌​​‌‌‍​​‌​‌‌​‌‍​​‌‌​​​​‍​‌‌‌‌​​​‍​​‌‌​‌​​‍​‌​​​‌​‌‍​​‌‌​‌​​‍​​‌‌‌​​‌‍​​‌‌​‌​‌‍​​‌‌​​‌​‍​​‌‌​‌​‌‍​​‌‌​‌‌​‍​​‌‌​‌​​‍​​‌‌​‌​‌‍​​‌‌​‌​​‍​‌​​​‌​‌‍﻿
// ============================================================================
// Module: CompileTimeContracts.hpp
// Specification: Capa 1 de Seguridad Formal en Tiempo de Compilación (C++20)
// Architecture: consteval / constexpr / static_assert / C++20 Concepts
// Autor Principal & Creador: NirvenLabs
// Co-Diseñado por: Nirven Node Labs + Raven Local + Antigravity Co-Arquitecto
// Watermark: 0x4E495256454E
// ============================================================================

#pragma once

#include <concepts>
#include <cstdint>
#include <limits>
#include <type_traits>

namespace Raven::Core::Contracts {

    // --- CONCEPTOS C++20 DE SILICIO ---

    template <typename T>
    concept NumericSiliconScalar = std::is_arithmetic_v<T> && !std::is_same_v<T, bool>;

    template <typename T>
    concept PowerOfTwoBounded = requires {
        requires (T::CAPACITY & (T::CAPACITY - 1)) == 0;
        requires T::CAPACITY > 0;
    };

    // --- CONTRATOS ESTÁTICOS VERIFICADOS EN COMPILACIÓN ---

    template <NumericSiliconScalar T>
    [[nodiscard]] constexpr T safe_div(T num, T den) noexcept {
        // En tiempo de compilación o ejecución, previene división por cero
        if (den == 0) return 0;
        return num / den;
    }

    template <size_t BufferSize, size_t RequiredAlignment = 64>
    struct VerifiedBufferContract {
        static_assert(BufferSize > 0, "El buffer debe tener tamaño estrictamente positivo");
        static_assert((RequiredAlignment & (RequiredAlignment - 1)) == 0, "Alineación debe ser potencia de 2");
        static_assert(BufferSize % RequiredAlignment == 0, "El tamaño del buffer debe ser múltiplo de la alineación para evitar false sharing");
        static constexpr bool IS_VALID = true;
    };

    template <uint32_t MinElo, uint32_t MaxElo>
    struct EloContract {
        static_assert(MinElo < MaxElo, "MinElo debe ser estrictamente menor que MaxElo");
        static_assert(MaxElo <= 4000, "MaxElo no puede superar los límites teóricos del silicio (4000 ELO)");
        static constexpr uint32_t RANGE = MaxElo - MinElo;
    };

    template <size_t CacheLine = 64>
    consteval bool verify_cache_alignment(size_t type_size) {
        return (type_size <= CacheLine) ? (CacheLine % type_size == 0) : (type_size % CacheLine == 0);
    }

} // namespace Raven::Core::Contracts
