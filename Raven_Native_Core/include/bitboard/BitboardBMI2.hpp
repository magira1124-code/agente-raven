// NIRVEN_SOVEREIGN_GENESIS_CORE﻿​‌​​‌‌‌​‍​‌​​‌​​‌‍​‌​‌​​‌​‍​‌​‌​‌‌​‍​‌​​​‌​‌‍​‌​​‌‌‌​‍​‌​​‌‌​​‍​‌​​​​​‌‍​‌​​​​‌​‍​‌​‌​​‌‌‍​​‌​‌‌​‌‍​‌​‌​​‌‌‍​‌​​‌‌‌‌‍​‌​‌​‌‌​‍​‌​​​‌​‌‍​‌​‌​​‌​‍​‌​​​‌​‌‍​‌​​‌​​‌‍​‌​​​‌‌‌‍​‌​​‌‌‌​‍​​‌​‌‌​‌‍​‌​​​‌‌‌‍​‌​​​‌​‌‍​‌​​‌‌‌​‍​‌​​​‌​‌‍​‌​‌​​‌‌‍​‌​​‌​​‌‍​‌​‌​​‌‌‍​​‌​‌‌​‌‍​​‌‌​​​​‍​‌‌‌‌​​​‍​​‌‌​‌​​‍​‌​​​‌​‌‍​​‌‌​‌​​‍​​‌‌‌​​‌‍​​‌‌​‌​‌‍​​‌‌​​‌​‍​​‌‌​‌​‌‍​​‌‌​‌‌​‍​​‌‌​‌​​‍​​‌‌​‌​‌‍​​‌‌​‌​​‍​‌​​​‌​‌‍﻿
// ============================================================================
// Module: BitboardBMI2.hpp
// Specification: 64-bit Bitboard Engine con Intrínsecos de Silicio BMI2 (PEXT/PDEP)
// Architecture: C++20 | Branchless Bit Manipulation | 1-Clock Cycle Attack Masks
// Autor Principal & Creador: NirvenLabs
// Co-Diseñado por: Nirven Node Labs + Raven Local + Antigravity Co-Arquitecto
// Watermark: 0x4E495256454E
// ============================================================================

#pragma once

#include <cstdint>
#include <bit>
#include <immintrin.h>

namespace Raven::Core::Bitboard {

    using Bitboard64 = uint64_t;

    constexpr Bitboard64 EMPTY_BB = 0ULL;
    constexpr Bitboard64 UNIVERSE_BB = ~0ULL;

    // --- OPERACIONES BRANCHLESS DE SILICIO PURO ---

    [[nodiscard]] inline constexpr int popcount(Bitboard64 bb) noexcept {
        return std::popcount(bb);
    }

    [[nodiscard]] inline constexpr int lsb(Bitboard64 bb) noexcept {
        return std::countr_zero(bb);
    }

    [[nodiscard]] inline constexpr int msb(Bitboard64 bb) noexcept {
        return 63 - std::countl_zero(bb);
    }

    [[nodiscard]] inline constexpr Bitboard64 pop_lsb(Bitboard64& bb) noexcept {
        const int idx = std::countr_zero(bb);
        bb &= (bb - 1); // Brian Kernighan bit-clear en 1 ciclo
        return static_cast<Bitboard64>(1) << idx;
    }

    // --- INTRÍNSECOS BMI2: PEXT (Parallel Bit Extract) & PDEP (Parallel Bit Deposit) ---

    /**
     * PEXT (Parallel Bits Extract):
     * Comprime los bits dispersos del tablero de ocupación enmascarados por 'mask'
     * en un índice contiguo compacto comenzando desde el bit 0.
     * Latencia en hardware x86_64: 1 ciclo de reloj (Intel/AMD).
     */
    [[nodiscard]] inline uint64_t pext_index(Bitboard64 occupancy, Bitboard64 mask) noexcept {
#if defined(__BMI2__) || defined(_MSC_VER)
        return _pext_u64(occupancy, mask);
#else
        // Fallback genérico portable (Branchless SW emulation)
        uint64_t res = 0;
        for (uint64_t bb = 1; mask != 0; bb += bb) {
            if (occupancy & mask & -mask) res |= bb;
            mask &= (mask - 1);
        }
        return res;
#endif
    }

    /**
     * PDEP (Parallel Bits Deposit):
     * Desempaqueta un índice contiguo dispersándolo en las posiciones marcadas por 'mask'.
     */
    [[nodiscard]] inline Bitboard64 pdep_mask(uint64_t val, Bitboard64 mask) noexcept {
#if defined(__BMI2__) || defined(_MSC_VER)
        return _pdep_u64(val, mask);
#else
        Bitboard64 res = 0;
        for (uint64_t bb = 1; mask != 0; bb += bb) {
            if (val & bb) res |= (mask & -mask);
            mask &= (mask - 1);
        }
        return res;
#endif
    }

    // --- TABLA DE ATAQUES SLIDING POR PEXT (RAYOS DE TORRE Y ALFIL) ---

    struct SlidingPextTable {
        Bitboard64 mask;
        uint32_t offset;
    };

    class SovereignPextEngine {
    private:
        static constexpr size_t ROOK_TABLE_SIZE   = 102400; // Total estados PEXT compactos torre
        static constexpr size_t BISHOP_TABLE_SIZE = 5248;   // Total estados PEXT compactos alfil

        // Tablas alineadas a 64 bytes para residir en Caché L3
        alignas(64) Bitboard64 rook_attacks_[ROOK_TABLE_SIZE];
        alignas(64) Bitboard64 bishop_attacks_[BISHOP_TABLE_SIZE];

        SlidingPextTable rook_tables_[64];
        SlidingPextTable bishop_tables_[64];

        bool initialized_{false};

        // Generador matemático determinista de rayos (ejecutado sólo una vez en boot)
        Bitboard64 generate_ray_attacks(int sq, Bitboard64 occ, const int dr[4], const int df[4]) noexcept {
            Bitboard64 attacks = 0;
            const int r = sq / 8;
            const int f = sq % 8;

            for (int i = 0; i < 4; ++i) {
                int cr = r + dr[i];
                int cf = f + df[i];

                while (cr >= 0 && cr < 8 && cf >= 0 && cf < 8) {
                    const int target_sq = cr * 8 + cf;
                    attacks |= (1ULL << target_sq);
                    if (occ & (1ULL << target_sq)) break; // Oclusion detectada
                    cr += dr[i];
                    cf += df[i];
                }
            }
            return attacks;
        }

    public:
        SovereignPextEngine() noexcept {
            initialize();
        }

        void initialize() noexcept {
            if (initialized_) return;

            uint32_t rook_offset = 0;
            uint32_t bishop_offset = 0;

            const int rook_dr[4]   = { 1, -1, 0, 0 };
            const int rook_df[4]   = { 0, 0, 1, -1 };
            const int bishop_dr[4] = { 1, -1, 1, -1 };
            const int bishop_df[4] = { 1, -1, -1, 1 };

            for (int sq = 0; sq < 64; ++sq) {
                // Máscara relevante excluyendo bordes
                Bitboard64 r_mask = 0;
                Bitboard64 b_mask = 0;

                const int r = sq / 8;
                const int f = sq % 8;

                for (int cr = r + 1; cr < 7; ++cr) r_mask |= (1ULL << (cr * 8 + f));
                for (int cr = r - 1; cr > 0; --cr) r_mask |= (1ULL << (cr * 8 + f));
                for (int cf = f + 1; cf < 7; ++cf) r_mask |= (1ULL << (r * 8 + cf));
                for (int cf = f - 1; cf > 0; --cf) r_mask |= (1ULL << (r * 8 + cf));

                for (int cr = r + 1, cf = f + 1; cr < 7 && cf < 7; ++cr, ++cf) b_mask |= (1ULL << (cr * 8 + cf));
                for (int cr = r + 1, cf = f - 1; cr < 7 && cf > 0; ++cr, --cf) b_mask |= (1ULL << (cr * 8 + cf));
                for (int cr = r - 1, cf = f + 1; cr > 0 && cf < 7; --cr, ++cf) b_mask |= (1ULL << (cr * 8 + cf));
                for (int cr = r - 1, cf = f - 1; cr > 0 && cf > 0; --cr, --cf) b_mask |= (1ULL << (cr * 8 + cf));

                rook_tables_[sq] = { r_mask, rook_offset };
                bishop_tables_[sq] = { b_mask, bishop_offset };

                const uint64_t r_patterns = 1ULL << popcount(r_mask);
                const uint64_t b_patterns = 1ULL << popcount(b_mask);

                for (uint64_t i = 0; i < r_patterns; ++i) {
                    const Bitboard64 occ = pdep_mask(i, r_mask);
                    rook_attacks_[rook_offset + i] = generate_ray_attacks(sq, occ, rook_dr, rook_df);
                }
                rook_offset += static_cast<uint32_t>(r_patterns);

                for (uint64_t i = 0; i < b_patterns; ++i) {
                    const Bitboard64 occ = pdep_mask(i, b_mask);
                    bishop_attacks_[bishop_offset + i] = generate_ray_attacks(sq, occ, bishop_dr, bishop_df);
                }
                bishop_offset += static_cast<uint32_t>(b_patterns);
            }

            initialized_ = true;
        }

        /**
         * ATAQUE DE TORRE EN 1 CICLO VÍA PEXT:
         * No hay bucles, no hay branches, no hay saltos condicionales.
         */
        [[nodiscard]] inline Bitboard64 rook_attacks(int sq, Bitboard64 occupancy) const noexcept {
            const auto& t = rook_tables_[sq];
            const uint64_t idx = pext_index(occupancy, t.mask);
            return rook_attacks_[t.offset + idx];
        }

        /**
         * ATAQUE DE ALFIL EN 1 CICLO VÍA PEXT:
         */
        [[nodiscard]] inline Bitboard64 bishop_attacks(int sq, Bitboard64 occupancy) const noexcept {
            const auto& t = bishop_tables_[sq];
            const uint64_t idx = pext_index(occupancy, t.mask);
            return bishop_attacks_[t.offset + idx];
        }

        /**
         * ATAQUE DE DAMA: Unión branchless de Torre + Alfil
         */
        [[nodiscard]] inline Bitboard64 queen_attacks(int sq, Bitboard64 occupancy) const noexcept {
            return rook_attacks(sq, occupancy) | bishop_attacks(sq, occupancy);
        }
    };

} // namespace Raven::Core::Bitboard
