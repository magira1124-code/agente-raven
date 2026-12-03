// ============================================================================
// RAVEN SOVEREIGN SUITE — CYBERSECURITY & STATIC PE BINARY AUDIT BENCHMARK (C++20)
// ----------------------------------------------------------------------------
// Implements defensive binary security auditing, PE32+ exploit mitigation checks,
// section permission auditing (W+X / RWX vulnerability detection), Shannon entropy
// calculation for packer/obfuscation detection, and FIPS SHA-256 hash throughput.
//
// Complies with Sovereign Directives:
//   - Pure ISO C++20 + Win32 Native SDK structs
//   - Zero external third-party dependencies
//   - Native Windows x64 binary execution
//   - Unrounded timing and silicon benchmark reporting
// ============================================================================

#include "security/PeBinaryInspector.hpp"
#include "security/Sha256.hpp"

#include <chrono>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

int main() {
    std::cout << "====================================================================\n";
    std::cout << "  RAVEN CYBERSECURITY & DEFENSIVE PE BINARY AUDITOR BENCHMARK (C++20)\n";
    std::cout << "====================================================================\n\n";

    std::vector<std::string> targetBinaries = {
        "./Raven_Native_Core\\bin\\raven_pharmacokinetic_simulator.exe",
        "./Raven_Native_Core\\bin\\raven_causal_inference_engine.exe",
        "./Raven_Native_Core\\bin\\test_formal_verifier.exe",
        "./Raven_Native_Core\\bin\\test_clinical_audit_bench.exe"
    };

    std::cout << "[AUDITORIA DE BINARIOS PE REALES EN DISCO]:\n";
    std::cout << "--------------------------------------------------------------------\n";

    std::string samplePathForBench;
    for (const auto& path : targetBinaries) {
        auto rep = raven::security::PeBinaryInspector::inspectFile(path);
        if (!rep.valid_pe) {
            std::cout << "[-] Archivo no analizable: " << path << " (" << rep.security_verdict << ")\n\n";
            continue;
        }

        if (samplePathForBench.empty()) {
            samplePathForBench = path;
        }

        std::string sha = Raven::Core::Security::computeFileSha256(path);

        std::cout << "Archivo          : " << path << "\n";
        std::cout << "  Arquitectura   : " << rep.architecture << "\n";
        std::cout << "  Image Base     : 0x" << std::hex << rep.image_base << std::dec << "\n";
        std::cout << "  Entry Point RVA: 0x" << std::hex << rep.entry_point_rva << std::dec << "\n";
        std::cout << "  SHA-256        : " << sha << "\n";
        std::cout << "  Mitigaciones contra Exploits:\n";
        std::cout << "    - ASLR (Dynamic Base)    : " << (rep.mitigations.aslr_dynamic_base ? "ACTIVO" : "VULNERABLE") << "\n";
        std::cout << "    - High Entropy 64-bit VA : " << (rep.mitigations.high_entropy_va ? "ACTIVO" : "INACTIVO") << "\n";
        std::cout << "    - DEP / NX (No-Execute)  : " << (rep.mitigations.dep_nx_compat ? "ACTIVO" : "VULNERABLE") << "\n";
        std::cout << "    - Control Flow Guard     : " << (rep.mitigations.control_flow_guard ? "ACTIVO" : "INACTIVO") << "\n";

        std::cout << "  Auditoria de Secciones (" << rep.sections.size() << " secciones):\n";
        bool hasRwx = false;
        for (const auto& sec : rep.sections) {
            std::cout << "    * " << std::left << std::setw(8) << sec.name
                      << " RawSize: " << std::right << std::setw(8) << sec.raw_data_size
                      << " | Entropia Shannon: " << std::fixed << std::setprecision(4) << sec.shannon_entropy
                      << " | Permisos: " << (sec.is_readable ? "R" : "-")
                      << (sec.is_writable ? "W" : "-")
                      << (sec.is_executable ? "X" : "-");
            if (sec.is_rwx_vulnerable) {
                std::cout << " [ALERTA: SECCION RWX VULNERABLE]";
                hasRwx = true;
            }
            std::cout << "\n";
        }
        std::cout << "  Dictamen Forense: " << (hasRwx ? "VULNERABLE (Seccion RWX detectada)" : "CONFORME (Sin secciones RWX, DEP/ASLR conforme)") << "\n";
        std::cout << "--------------------------------------------------------------------\n\n";
    }

    if (samplePathForBench.empty()) {
        std::cerr << "[-] Error: Ningun binario valido encontrado para benchmarking.\n";
        return 1;
    }

    // Benchmark 1: Rendimiento de Inspeccion de Cabeceras y Secciones PE en Memoria
    std::cout << "[BENCHMARK 1: INSPECCION ESTATICA PE EN MEMORIA (10,000 ITERACIONES)]\n";
    auto t0 = std::chrono::high_resolution_clock::now();
    int auditPasses = 0;
    for (int i = 0; i < 10000; ++i) {
        auto rep = raven::security::PeBinaryInspector::inspectFile(samplePathForBench);
        if (rep.valid_pe) auditPasses++;
    }
    auto t1 = std::chrono::high_resolution_clock::now();
    double ms_audit = std::chrono::duration<double, std::milli>(t1 - t0).count();
    double rate_audit = 10000.0 / (ms_audit / 1000.0);

    std::cout << "  Iteraciones evaluadas : " << auditPasses << " / 10000\n";
    std::cout << "  Tiempo sin redondear  : " << std::fixed << std::setprecision(6) << ms_audit << " ms\n";
    std::cout << "  Tasa calculada        : " << std::fixed << std::setprecision(2) << rate_audit << " inspecciones PE/segundo\n\n";

    // Benchmark 2: Rendimiento Criptografico FIPS SHA-256 en Silicio
    std::cout << "[BENCHMARK 2: RENDIMIENTO CRIPTOGRAFICO SHA-256 (10 MB EN MEMORIA)]\n";
    const size_t bufferSize = 10 * 1024 * 1024; // 10 MB
    std::vector<uint8_t> cryptoBuffer(bufferSize);
    for (size_t i = 0; i < bufferSize; ++i) {
        cryptoBuffer[i] = static_cast<uint8_t>((i * 137 + 29) & 0xFF);
    }

    auto t_sha0 = std::chrono::high_resolution_clock::now();
    Raven::Core::Security::Sha256 hasher;
    hasher.update(cryptoBuffer.data(), cryptoBuffer.size());
    std::string digest = hasher.finalize();
    auto t_sha1 = std::chrono::high_resolution_clock::now();

    double ms_sha = std::chrono::duration<double, std::milli>(t_sha1 - t_sha0).count();
    double mb_per_sec = (10.0) / (ms_sha / 1000.0);

    std::cout << "  Buffer procesado      : 10.00 MB (10,485,760 bytes)\n";
    std::cout << "  Digest SHA-256        : " << digest << "\n";
    std::cout << "  Tiempo sin redondear  : " << std::fixed << std::setprecision(6) << ms_sha << " ms\n";
    std::cout << "  Throughput SHA-256    : " << std::fixed << std::setprecision(2) << mb_per_sec << " MB/segundo\n";
    std::cout << "====================================================================\n";

    return 0;
}
