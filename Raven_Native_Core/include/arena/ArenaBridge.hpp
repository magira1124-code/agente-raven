// NIRVEN_SOVEREIGN_GENESIS_CORE﻿​‌​​‌‌‌​‍​‌​​‌​​‌‍​‌​‌​​‌​‍​‌​‌​‌‌​‍​‌​​​‌​‌‍​‌​​‌‌‌​‍​‌​​‌‌​​‍​‌​​​​​‌‍​‌​​​​‌​‍​‌​‌​​‌‌‍​​‌​‌‌​‌‍​‌​‌​​‌‌‍​‌​​‌‌‌‌‍​‌​‌​‌‌​‍​‌​​​‌​‌‍​‌​‌​​‌​‍​‌​​​‌​‌‍​‌​​‌​​‌‍​‌​​​‌‌‌‍​‌​​‌‌‌​‍​​‌​‌‌​‌‍​‌​​​‌‌‌‍​‌​​​‌​‌‍​‌​​‌‌‌​‍​‌​​​‌​‌‍​‌​‌​​‌‌‍​‌​​‌​​‌‍​‌​‌​​‌‌‍​​‌​‌‌​‌‍​​‌‌​​​​‍​‌‌‌‌​​​‍​​‌‌​‌​​‍​‌​​​‌​‌‍​​‌‌​‌​​‍​​‌‌‌​​‌‍​​‌‌​‌​‌‍​​‌‌​​‌​‍​​‌‌​‌​‌‍​​‌‌​‌‌​‍​​‌‌​‌​​‍​​‌‌​‌​‌‍​​‌‌​‌​​‍​‌​​​‌​‌‍﻿
// ============================================================================
// Module: ArenaBridge.hpp
// Specification: Puente de Memoria y Telemetría Cero para Raven Arena CXSL
// Architecture: C++20 | Shared State con arena_score.json y DirectX UI
// Autor Principal & Creador: NirvenLabs
// Co-Diseñado por: Nirven Node Labs + Raven Local + Antigravity Co-Arquitecto
// Watermark: 0x4E495256454E
// ============================================================================

#pragma once

#include <cstdint>
#include <atomic>
#include <string>
#include <fstream>

namespace Raven::Core::Arena {

    struct alignas(64) LiveArenaState {
        std::atomic<uint64_t> total_games{0};
        std::atomic<uint64_t> wins{0};
        std::atomic<uint64_t> losses{0};
        std::atomic<uint64_t> draws{0};
        std::atomic<uint32_t> current_elo{1920};
        std::atomic<float>    pesto_score{0.0f};
        std::atomic<double>   games_per_second{0.0};
        std::atomic<uint32_t> active_level{1};
    };

    class ArenaStatePublisher {
    private:
        LiveArenaState state_;

    public:
        ArenaStatePublisher() noexcept = default;

        void record_match(int result, float pesto, double gps, uint32_t elo) noexcept {
            state_.total_games.fetch_add(1, std::memory_order_relaxed);
            if (result > 0) state_.wins.fetch_add(1, std::memory_order_relaxed);
            else if (result < 0) state_.losses.fetch_add(1, std::memory_order_relaxed);
            else state_.draws.fetch_add(1, std::memory_order_relaxed);

            state_.pesto_score.store(pesto, std::memory_order_relaxed);
            state_.games_per_second.store(gps, std::memory_order_relaxed);
            state_.current_elo.store(elo, std::memory_order_relaxed);
        }

        // Serialización atómica rápida hacia arena_score.json
        bool export_json(const std::string& path) const {
            std::ofstream f(path, std::ios::trunc);
            if (!f.is_open()) return false;

            const uint64_t g = state_.total_games.load();
            const uint64_t w = state_.wins.load();
            const uint64_t l = state_.losses.load();
            const uint64_t d = state_.draws.load();
            const uint32_t elo = state_.current_elo.load();
            const float pesto = state_.pesto_score.load();
            const double gps = state_.games_per_second.load();

            f << "{\n"
              << "  \"total_games\": " << g << ",\n"
              << "  \"wins\": " << w << ",\n"
              << "  \"losses\": " << l << ",\n"
              << "  \"draws\": " << d << ",\n"
              << "  \"elo\": " << elo << ",\n"
              << "  \"pesto\": " << pesto << ",\n"
              << "  \"games_per_sec\": " << gps << ",\n"
              << "  \"engine\": \"Raven Native Core C++20 (BMI2 + SPSC)\"\n"
              << "}\n";
            return true;
        }

        [[nodiscard]] const LiveArenaState& state() const noexcept { return state_; }
    };

} // namespace Raven::Core::Arena
