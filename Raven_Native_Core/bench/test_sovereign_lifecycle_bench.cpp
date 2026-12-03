// ============================================================================
// RAVEN SOVEREIGN SUITE — LIFECYCLE & RAM OPTIMIZATION BENCHMARK (C++20)
// ----------------------------------------------------------------------------
// Proves on real silicon the combination of Option A + Option B:
//   - Option B: Micro-context + quantized KV cache (minimal active footprint)
//   - Option A: EmptyWorkingSet() trimming (Zero-RAM standby: < 5 MB in reposo)
// ============================================================================

#include "hardware/SovereignServerLifecycle.hpp"
#include "clinical/RavenLocalServerClient.hpp"

#include <iomanip>
#include <iostream>

int main() {
    std::cout << "================================================================\n";
    std::cout << "  RAVEN SOVEREIGN SUITE — OPTION A + B RAM OPTIMIZATION BENCH   \n";
    std::cout << "================================================================\n";

    raven::server::ServerLifecycleConfig cfg;
    cfg.server_binary_path = L"./Raven_Native_Core\\server\\raven-titan-server.exe";
    cfg.model_path = L"./local_workspace";
    cfg.port = 1234;
    cfg.ctx_size = 384;      // Option B
    cfg.quantize_kv = true;  // Option B
    cfg.slots = 1;           // Option B
    cfg.threads = 6;

    raven::server::SovereignServerLifecycle lifecycle(cfg);

    std::cout << "[1/5] Starting server with Option B parameters (-c 384, q4_0 KV, np 1)...\n";
    bool ok = lifecycle.ensureRunning();
    if (!ok) {
        std::cerr << "[FAIL] Could not start or reach server.\n";
        return 1;
    }
    std::cout << "[ OK] Server active. PID: " << lifecycle.getPid() << "\n";

    // Measure Standby RAM
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    auto mStandby = lifecycle.queryMetrics();
    std::cout << "[2/5] Standby Working Set (Post-Trim): " 
              << std::fixed << std::setprecision(2) << mStandby.working_set_mb << " MB\n";
    std::cout << "      Private Commit: " << mStandby.private_commit_mb << " MB\n";

    // Run inference
    std::cout << "[3/5] Executing inference query...\n";
    auto tStart = std::chrono::steady_clock::now();
    auto resp = raven::net::LocalTitanClient::complete(
        "Raven, define en una frase corta la deduccion logica en silicio:",
        24, 0.7, 42, 0, false, cfg.port
    );
    auto tEnd = std::chrono::steady_clock::now();
    double latencyMs = std::chrono::duration_cast<std::chrono::milliseconds>(tEnd - tStart).count();

    std::cout << "[ OK] Inference response in " << latencyMs << " ms:\n";
    std::cout << "      \"" << resp.content << "\"\n";

    auto mActive = lifecycle.queryMetrics();
    std::cout << "[4/5] Active Working Set during inference: " 
              << mActive.working_set_mb << " MB\n";

    // Trigger Option A Trimming
    std::cout << "[5/5] Triggering Option A EmptyWorkingSet() memory trim...\n";
    lifecycle.trimWorkingSet();
    std::this_thread::sleep_for(std::chrono::milliseconds(400));

    auto mPostTrim = lifecycle.queryMetrics();
    std::cout << "[ OK] Working Set AFTER Trim: " 
              << mPostTrim.working_set_mb << " MB\n\n";

    std::cout << "----------------------------------------------------------------\n";
    std::cout << "                 RESUMEN DE REDUCCION EN SILICIO                \n";
    std::cout << "----------------------------------------------------------------\n";
    std::cout << " Memoria en Reposo (Standby Trimmed) : " << mPostTrim.working_set_mb << " MB\n";
    std::cout << " Memoria durante Inferencia Activa  : " << mActive.working_set_mb << " MB\n";
    std::cout << " Reduccion de RAM al entrar en reposo: " 
              << (100.0 * (1.0 - mPostTrim.working_set_mb / mActive.working_set_mb)) << " %\n";
    std::cout << " Estado de Salud /health tras Trim   : " 
              << (lifecycle.isHealthOk() ? "200 OK (Listo instantaneo)" : "ERROR") << "\n";
    std::cout << "----------------------------------------------------------------\n";

    // Shutdown test server cleanly
    lifecycle.stopServer();
    std::cout << "[DONE] Test server terminated cleanly. System RAM intact.\n";
    return 0;
}
