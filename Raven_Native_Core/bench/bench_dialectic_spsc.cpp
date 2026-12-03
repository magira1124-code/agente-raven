// NIRVEN_SOVEREIGN_GENESIS_CORE﻿​‌​​‌‌‌​‍​‌​​‌​​‌‍​‌​‌​​‌​‍​‌​‌​‌‌​‍​‌​​​‌​‌‍​‌​​‌‌‌​‍​‌​​‌‌​​‍​‌​​​​​‌‍​‌​​​​‌​‍​‌​‌​​‌‌‍​​‌​‌‌​‌‍​‌​‌​​‌‌‍​‌​​‌‌‌‌‍​‌​‌​‌‌​‍​‌​​​‌​‌‍​‌​‌​​‌​‍​‌​​​‌​‌‍​‌​​‌​​‌‍​‌​​​‌‌‌‍​‌​​‌‌‌​‍​​‌​‌‌​‌‍​‌​​​‌‌‌‍​‌​​​‌​‌‍​‌​​‌‌‌​‍​‌​​​‌​‌‍​‌​‌​​‌‌‍​‌​​‌​​‌‍​‌​‌​​‌‌‍​​‌​‌‌​‌‍​​‌‌​​​​‍​‌‌‌‌​​​‍​​‌‌​‌​​‍​‌​​​‌​‌‍​​‌‌​‌​​‍​​‌‌‌​​‌‍​​‌‌​‌​‌‍​​‌‌​​‌​‍​​‌‌​‌​‌‍​​‌‌​‌‌​‍​​‌‌​‌​​‍​​‌‌​‌​‌‍​​‌‌​‌​​‍​‌​​​‌​‌‍﻿
// ============================================================================
// Module: bench_dialectic_spsc.cpp
// Specification: Benchmark de Latencia y Throughput del Debate Dialéctico en L3
// ============================================================================

#include "concurrency/SPSCQueue.hpp"
#include "hardware/ThreadAffinity.hpp"
#include "dialectic/TwinDialectic.hpp"
#include <iostream>
#include <thread>
#include <vector>
#include <chrono>

using namespace Raven::Core;

int main() {
    std::cout << "╔══════════════════════════════════════════════════════════════════════╗\n";
    std::cout << "║       RAVEN NATIVE CORE — BENCHMARK DIALÉCTICO EN SILICIO (C++20)    ║\n";
    std::cout << "║       Alpha (Core 0) <---> Beta (Core 1) | Colas SPSC Lock-Free L3   ║\n";
    std::cout << "╚══════════════════════════════════════════════════════════════════════╝\n\n";

    constexpr size_t NUM_ITERATIONS = 1'000'000;
    Dialectic::TwinDialecticEngine<2048> engine(0, 1);

    std::atomic<bool> ready{false};
    std::atomic<bool> done{false};

    // Hilo Consumidor (Beta - Core 1)
    std::thread beta_thread([&]() {
        Hardware::pin_current_thread_to_core(1);
        ready.store(true);

        Dialectic::DialecticProposal prop;
        size_t processed = 0;

        while (processed < NUM_ITERATIONS) {
            if (engine.poll_proposal(prop)) {
                Dialectic::DialecticVerdict verdict;
                verdict.proposal_id = prop.proposal_id;
                verdict.approved = (prop.evaluated_score > 0);
                verdict.counter_invariant_code = 0;
                verdict.verdict_timestamp_ns = prop.timestamp_ns;

                while (!engine.submit_verdict(std::move(verdict))) {
                    // Backpressure spin
                }
                processed++;
            }
        }
    });

    // Hilo Productor (Alpha - Core 0)
    std::thread alpha_thread([&]() {
        Hardware::pin_current_thread_to_core(0);
        while (!ready.load()) {}

        auto start = std::chrono::high_resolution_clock::now();

        Dialectic::DialecticVerdict verdict;
        for (size_t i = 0; i < NUM_ITERATIONS; ++i) {
            Dialectic::DialecticProposal prop;
            prop.proposal_id = i;
            prop.evaluated_score = 42;
            prop.branch_hash = 0xABCD1234;
            prop.timestamp_ns = i;

            while (!engine.submit_proposal(std::move(prop))) {
                // Backpressure spin
            }

            while (!engine.poll_verdict(verdict)) {
                // Wait for verdict
            }
        }

        auto end = std::chrono::high_resolution_clock::now();
        auto total_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();

        double avg_ns = static_cast<double>(total_ns) / NUM_ITERATIONS;
        double ops_sec = (static_cast<double>(NUM_ITERATIONS) / total_ns) * 1'000'000'000.0;

        std::cout << "[+] ITERACIONES COMPLETADAS : " << NUM_ITERATIONS << "\n";
        std::cout << "[+] TIEMPO TOTAL            : " << (total_ns / 1'000'000) << " ms\n";
        std::cout << "[+] LATENCIA MEDIA ROUNDTRIP: " << avg_ns << " ns por debate completo\n";
        std::cout << "[+] THROUGHPUT DEBATE L3    : " << static_cast<uint64_t>(ops_sec) << " debates/segundo\n";
        std::cout << "\n[Q.E.D.] DEBATE EN SILICIO COMPLETADO CON CERO SOBRECARGA DE RED.\n";
    });

    alpha_thread.join();
    beta_thread.join();

    return 0;
}
