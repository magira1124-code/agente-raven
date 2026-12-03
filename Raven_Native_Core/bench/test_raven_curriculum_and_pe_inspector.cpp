// ============================================================================
// RAVEN SOVEREIGN SUITE — AUTONOMOUS CURRICULUM & PE INSPECTOR BENCH (C++20)
// ----------------------------------------------------------------------------
// Executes and validates Raven's autonomous self-training curriculum:
//   1. Archive.org Open Access Literature Ingestion (WinHTTP pure C++20).
//   2. Native PE Binary Reverse Engineering & Exploit Mitigation Audit.
// ============================================================================

#include "curriculum/ArchiveOrgCurriculumEngine.hpp"
#include "security/PeBinaryInspector.hpp"

#include <iomanip>
#include <iostream>

int main() {
    std::cout << "================================================================\n";
    std::cout << "  RAVEN SOVEREIGN SUITE — AUTONOMOUS CURRICULUM & REVERSING BENCH \n";
    std::cout << "================================================================\n\n";

    // -------------------------------------------------------------------------
    // ETAPA 1: Ingesta y Estructuración de Literatura de Archive.org
    // -------------------------------------------------------------------------
    std::cout << ">>> [ETAPA 1] Consultando Catálogo Abierto de Archive.org...\n";
    auto tracks = raven::curriculum::ArchiveOrgCurriculumEngine::buildCurriculumMatrix();

    int totalBooks = 0;
    for (const auto& track : tracks) {
        std::cout << "\n----------------------------------------------------------------\n";
        std::cout << "  TRACK: " << track.priority_name << "\n";
        std::cout << "----------------------------------------------------------------\n";
        if (track.books.empty()) {
            std::cout << "  [AVISO] No se obtuvieron libros en este track o timeout de red.\n";
        }
        for (const auto& b : track.books) {
            std::cout << "  * [" << b.year << "] " << b.title << "\n";
            std::cout << "    Autor: " << (b.creator.empty() ? "N/A" : b.creator) 
                      << " | Descargas: " << b.downloads 
                      << " | ID: " << b.identifier << "\n";
            totalBooks++;
        }
    }
    std::cout << "\n[ OK] Total de obras indexadas por Raven: " << totalBooks << "\n\n";

    // -------------------------------------------------------------------------
    // ETAPA 2: Demostración de Reverse Engineering en Silicio (PE Inspector)
    // -------------------------------------------------------------------------
    std::cout << ">>> [ETAPA 2] Inspección y Desensamblado Estático de Binarios PE...\n";

    std::vector<std::string> binariesToInspect = {
        "./Raven_Native_Core\\bin\\test_clinical_audit_bench.exe",
        "./Raven_Native_Core\\bin\\rvfl.exe",
        "./Raven_Native_Core\\server\\raven-titan-server.exe"
    };

    for (const auto& binPath : binariesToInspect) {
        std::cout << "\n----------------------------------------------------------------\n";
        std::cout << "  ANALIZANDO BINARIO: " << binPath << "\n";
        std::cout << "----------------------------------------------------------------\n";

        auto rep = raven::security::PeBinaryInspector::inspectFile(binPath);
        if (!rep.valid_pe) {
            std::cout << "  [ERROR] No es un binario PE válido: " << rep.security_verdict << "\n";
            continue;
        }

        std::cout << "  Arquitectura : " << rep.architecture << "\n";
        std::cout << "  Image Base   : 0x" << std::hex << rep.image_base << std::dec << "\n";
        std::cout << "  Entry Point  : 0x" << std::hex << rep.entry_point_rva << std::dec << "\n";
        std::cout << "  Mitigaciones de Seguridad (Exploit Hardening):\n";
        std::cout << "    - ASLR (Dynamic Base)    : " << (rep.mitigations.aslr_dynamic_base ? "[SI] Activo" : "[NO] Vulnerable") << "\n";
        std::cout << "    - High Entropy 64-bit VA : " << (rep.mitigations.high_entropy_va ? "[SI] Activo" : "[NO] Inactivo") << "\n";
        std::cout << "    - DEP / NX Protection    : " << (rep.mitigations.dep_nx_compat ? "[SI] Activo" : "[NO] Vulnerable") << "\n";
        std::cout << "    - Control Flow Guard     : " << (rep.mitigations.control_flow_guard ? "[SI] Activo" : "[NO] Inactivo") << "\n";
        std::cout << "  Veredicto de Seguridad     : " << rep.security_verdict << "\n";

        std::cout << "  Secciones del Binario y Entropía de Shannon:\n";
        for (const auto& sec : rep.sections) {
            std::cout << "    " << std::left << std::setw(10) << sec.name
                      << " VSize: " << std::right << std::setw(8) << sec.virtual_size
                      << " | Entropía: " << std::fixed << std::setprecision(3) << sec.shannon_entropy
                      << " | Perms: "
                      << (sec.is_readable ? "R" : "-")
                      << (sec.is_writable ? "W" : "-")
                      << (sec.is_executable ? "X" : "-");
            if (sec.is_rwx_vulnerable) {
                std::cout << " [PELIGRO: SECCIÓN RWX EJECUTABLE Y MODIFICABLE]";
            }
            std::cout << "\n";
        }

        std::cout << "  Dependencias DLL Importadas:\n";
        for (const auto& dll : rep.imported_dlls) {
            std::cout << "    -> " << dll << "\n";
        }
    }

    std::cout << "\n================================================================\n";
    std::cout << "  [EXITO] TODAS LAS CAPACIDADES EJECUTADAS EN SILICIO PURO C++20 \n";
    std::cout << "================================================================\n";
    return 0;
}
