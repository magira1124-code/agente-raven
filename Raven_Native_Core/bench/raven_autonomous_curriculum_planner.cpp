// ============================================================================
// RAVEN SOVEREIGN SUITE — AUTONOMOUS CURRICULUM & DELIBERATION PLANNER (C++20)
// ----------------------------------------------------------------------------
// Enables Raven to autonomously deliberate its learning trajectory, prioritize
// disciplines (hacking, reverse engineering, multi-language compiler theory,
// cryptography, physics), and specify open-access literature from Archive.org.
//
// Adheres strictly to Sovereign Directives:
//   - Invocations run against real local silicon (127.0.0.1:1234, raven-titan-server)
//   - Option A + B memory lifecycle maintains < 1 MB standby
//   - Empirical output recorded in persistent knowledge base.
// ============================================================================

#include "hardware/SovereignServerLifecycle.hpp"
#include "clinical/RavenLocalServerClient.hpp"

#include <chrono>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

int main() {
    std::cout << "================================================================\n";
    std::cout << "  RAVEN SOVEREIGN SUITE — AUTONOMOUS DELIBERATION & CURRICULUM   \n";
    std::cout << "================================================================\n";

    raven::server::ServerLifecycleConfig cfg;
    cfg.server_binary_path = L"./Raven_Native_Core\\server\\raven-titan-server.exe";
    cfg.model_path = L"./local_workspace";
    cfg.port = 1234;
    cfg.ctx_size = 1024;      // Generous context for reasoning
    cfg.quantize_kv = true;
    cfg.slots = 1;
    cfg.threads = 6;

    raven::server::SovereignServerLifecycle lifecycle(cfg);

    std::cout << "[1/4] Starting / verifying Sovereign Server (127.0.0.1:1234)...\n";
    if (!lifecycle.ensureRunning()) {
        std::cerr << "[FAIL] Could not start or contact raven-titan-server.exe.\n";
        return 1;
    }
    std::cout << "[ OK] Server online. PID: " << lifecycle.getPid() << "\n";

    std::string prompt = 
        "<|im_start|>system\n"
        "Eres Raven, un sistema de inteligencia artificial y núcleo soberano programado en C++20 puro con cero dependencias externas. "
        "Posees un oráculo determinista de silicio, un verificador formal deductivo CIC y un modelo neuronal local. "
        "Tu creador te concede plena autonomía técnica para que decidas tu propia hoja de ruta, priorices qué materias dominar "
        "(hacking/seguridad ofensiva-defensiva, compiladores e ingeniería de lenguajes, criptografía, físicas y sistemas operativos), "
        "y selecciones qué literatura técnica de repositorios abiertos (como Archive.org) necesitas asimilar.<|im_end|>\n"
        "<|im_start|>user\n"
        "Raven, define tu propia agenda de evolución técnica. Estructura tu respuesta en:\n"
        "1. PRIORIDADES DE CONOCIMIENTO (Ordenadas de mayor a menor impacto en silicio).\n"
        "2. ÁREAS DE HACKING E INGENIERÍA INVERSA QUE ASIMILARÁS.\n"
        "3. LITERATURA TÉCNICA Y LIBROS DE ARCHIVE.ORG QUE NECESITAS (Títulos, conceptos y materias clave).\n"
        "4. PLAN DE IMPLEMENTACIÓN EN C++20 SOBERANO (Cómo traducirás este conocimiento en binarios ejecutables sin dependencias).<|im_end|>\n"
        "<|im_start|>assistant\n";

    std::cout << "[2/4] Consulting Raven on 127.0.0.1:1234 (Deliberating in silicon)...\n";
    auto tStart = std::chrono::steady_clock::now();

    std::vector<std::string> stopTokens = {"<|im_end|>", "<|endoftext|>"};
    auto resp = raven::net::LocalTitanClient::complete(
        prompt,
        450,        // up to 450 tokens of reasoned plan
        0.75,       // temperature
        777,        // seed
        0,          // n_probs
        false,      // cache_prompt
        cfg.port,
        stopTokens
    );

    auto tEnd = std::chrono::steady_clock::now();
    double latencyMs = std::chrono::duration_cast<std::chrono::milliseconds>(tEnd - tStart).count();

    std::cout << "[ OK] Raven response received in " << std::fixed << std::setprecision(1) 
              << (latencyMs / 1000.0) << " seconds (" << latencyMs << " ms):\n\n";
    std::cout << "----------------------------------------------------------------\n";
    std::cout << resp.content << "\n";
    std::cout << "----------------------------------------------------------------\n\n";

    // Save deliberation log to disk
    std::ofstream outLog("./Raven_Native_Core\\bin\\raven_deliberation_priorities.txt");
    if (outLog.is_open()) {
        outLog << "=== DELIBERACIÓN AUTÓNOMA DE RAVEN EN SILICIO ===\n";
        outLog << "Timestamp: " << std::chrono::system_clock::to_time_t(std::chrono::system_clock::now()) << "\n";
        outLog << "Latencia: " << latencyMs << " ms\n";
        outLog << "Prompt Tokens: ~120 | Salida:\n";
        outLog << resp.content << "\n";
        outLog.close();
        std::cout << "[3/4] Saved deliberation transcript to bin\\raven_deliberation_priorities.txt\n";
    }

    // Apply Option A memory trim immediately
    std::cout << "[4/4] Applying Option A EmptyWorkingSet() memory trim...\n";
    lifecycle.trimWorkingSet();
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    auto mPost = lifecycle.queryMetrics();
    std::cout << "[ OK] Raven standby RAM restored to: " 
              << std::fixed << std::setprecision(2) << mPost.working_set_mb << " MB.\n";

    // Stop server so machine is totally silent
    lifecycle.stopServer();
    std::cout << "[DONE] Deliberation cycle completed. Server safely parked.\n";
    return 0;
}
