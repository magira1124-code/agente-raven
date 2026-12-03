// NIRVEN_SOVEREIGN_GENESIS_CORE﻿​‌​​‌‌‌​‍​‌​​‌​​‌‍​‌​‌​​‌​‍​‌​‌​‌‌​‍​‌​​​‌​‌‍​‌​​‌‌‌​‍​‌​​‌‌​​‍​‌​​​​​‌‍​‌​​​​‌​‍​‌​‌​​‌‌‍​​‌​‌‌​‌‍​‌​‌​​‌‌‍​‌​​‌‌‌‌‍​‌​‌​‌‌​‍​‌​​​‌​‌‍​‌​‌​​‌​‍​‌​​​‌​‌‍​‌​​‌​​‌‍​‌​​​‌‌‌‍​‌​​‌‌‌​‍​​‌​‌‌​‌‍​‌​​​‌‌‌‍​‌​​​‌​‌‍​‌​​‌‌‌​‍​‌​​​‌​‌‍​‌​‌​​‌‌‍​‌​​‌​​‌‍​‌​‌​​‌‌‍​​‌​‌‌​‌‍​​‌‌​​​​‍​‌‌‌‌​​​‍​​‌‌​‌​​‍​‌​​​‌​‌‍​​‌‌​‌​​‍​​‌‌‌​​‌‍​​‌‌​‌​‌‍​​‌‌​​‌​‍​​‌‌​‌​‌‍​​‌‌​‌‌​‍​​‌‌​‌​​‍​​‌‌​‌​‌‍​​‌‌​‌​​‍​‌​​​‌​‌‍﻿
// ============================================================================
// Module: TwinDialectic.hpp
// Specification: Dualidad Dialéctica Monolítica en Silicio (Alpha vs Beta)
// Architecture: C++20 | 2 Hilos Pinned | Colas SPSC Bidireccionales en Caché L3
// Autor Principal & Creador: NirvenLabs
// Co-Diseñado por: Nirven Node Labs + Raven Local + Antigravity Co-Arquitecto
// Watermark: 0x4E495256454E
// ============================================================================

#pragma once

#include "concurrency/SPSCQueue.hpp"
#include "hardware/ThreadAffinity.hpp"
#include <cstdint>
#include <string_view>
#include <thread>
#include <atomic>
#include <chrono>

namespace Raven::Core::Dialectic {

    struct DialecticProposal {
        uint64_t proposal_id{0};
        int32_t evaluated_score{0};
        uint32_t branch_hash{0};
        uint64_t timestamp_ns{0};
        bool requires_falsification{true};
    };

    struct DialecticVerdict {
        uint64_t proposal_id{0};
        bool approved{false};
        uint32_t counter_invariant_code{0};
        uint64_t verdict_timestamp_ns{0};
    };

    template <size_t QueueDepth = 1024>
    class TwinDialecticEngine {
    private:
        Concurrency::SPSCQueue<DialecticProposal, QueueDepth> alpha_to_beta_;
        Concurrency::SPSCQueue<DialecticVerdict, QueueDepth> beta_to_alpha_;

        std::atomic<bool> running_{false};
        std::atomic<uint64_t> debates_completed_{0};
        std::atomic<uint64_t> total_roundtrip_ns_{0};

        uint32_t core_alpha_{0};
        uint32_t core_beta_{1};

    public:
        TwinDialecticEngine(uint32_t core_alpha = 0, uint32_t core_beta = 1)
            : core_alpha_(core_alpha), core_beta_(core_beta) {}

        ~TwinDialecticEngine() {
            stop();
        }

        bool start() {
            if (running_.exchange(true)) return false;
            return true;
        }

        void stop() {
            running_.store(false, std::memory_order_release);
        }

        // Ejecutado por el Hilo 0 (Alpha - Tesis)
        bool submit_proposal(DialecticProposal&& prop) noexcept {
            return alpha_to_beta_.push(std::move(prop));
        }

        bool poll_verdict(DialecticVerdict& verdict) noexcept {
            return beta_to_alpha_.pop(verdict);
        }

        // Ejecutado por el Hilo 1 (Beta - Antítesis / Falsador)
        bool poll_proposal(DialecticProposal& prop) noexcept {
            return alpha_to_beta_.pop(prop);
        }

        bool submit_verdict(DialecticVerdict&& verdict) noexcept {
            return beta_to_alpha_.push(std::move(verdict));
        }

        [[nodiscard]] uint64_t debates_count() const noexcept {
            return debates_completed_.load(std::memory_order_relaxed);
        }
    };

} // namespace Raven::Core::Dialectic
