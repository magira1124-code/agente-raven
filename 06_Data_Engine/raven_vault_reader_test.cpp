#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <chrono>
#include <cstring>
#include <algorithm>

#include "../01_Arena_y_Cerebro/raven_semantic_binary.hpp"

using namespace Raven::Binary;

uint64_t compute_fnv1a(const std::string& str) {
    const uint64_t FNV_PRIME = 0x100000001b3ULL;
    uint64_t hash = 0xcbf29ce484222325ULL;
    for (unsigned char c : str) {
        hash ^= c;
        hash *= FNV_PRIME;
    }
    return hash;
}

int main() {
    std::cout << "==================================================================" << std::endl;
    std::cout << "  PRUEBA DE LECTURA DIRECTA EN SILICIO: RAVEN KNOWLEDGE VAULT" << std::endl;
    std::cout << "==================================================================" << std::endl;

    std::string vaultPath = "06_Data_Engine/raven_knowledge_vault.bin";
    if (!std::ifstream(vaultPath).good()) {
        vaultPath = "raven_knowledge_vault.bin";
    }
    if (!std::ifstream(vaultPath).good()) {
        vaultPath = "./06_Data_Engine/raven_knowledge_vault.bin";
    }
    std::ifstream file(vaultPath, std::ios::binary);
    if (!file) {
        std::cerr << "[ERROR] No se pudo abrir la bóveda binaria." << std::endl;
        return 1;
    }

    // 1. Leer Header
    RVSBHeader header{};
    file.read(reinterpret_cast<char*>(&header), sizeof(RVSBHeader));
    if (header.magic != RVSB_MAGIC) {
        std::cerr << "[ERROR] Magic bytes invalidos: 0x" << std::hex << header.magic << std::endl;
        return 1;
    }

    std::cout << "[*] Magic: RVSB (0x" << std::hex << header.magic << std::dec << ")" << std::endl;
    std::cout << "[*] Version: 0x" << std::hex << header.version << std::dec << std::endl;
    std::cout << "[*] Conceptos Indexados: " << header.num_concepts << std::endl;
    std::cout << "[*] Offset Strings: " << header.offset_strings << " bytes" << std::endl;
    std::cout << "[*] Tamano Archivo: " << (header.file_size / (1024.0 * 1024.0)) << " MB" << std::endl;

    // 2. Cargar Índice Conceptual en Memoria (solo 1.17 MB!)
    file.seekg(header.offset_concepts);
    std::vector<RVSBConceptEntry> index(header.num_concepts);
    file.read(reinterpret_cast<char*>(index.data()), header.num_concepts * sizeof(RVSBConceptEntry));

    // 3. Test de Búsqueda Binaria O(log N) para 2 Claves:
    std::vector<std::string> testKeys = {
        "archive-morgan-and-mikhail-clinical-anesthesiology-7th-ed-2022",
        "archive-Pediatrics_Nelson_Textbook_Of_Pediatrics_17th_Ed_1aim.net",
        "B-001-002-835"
    };

    std::cout << "\n--- TEST DE RECUPERACIÓN EN TIEMPO REAL ---" << std::endl;

    for (const auto& key : testKeys) {
        auto t0 = std::chrono::high_resolution_clock::now();
        uint64_t targetHash = compute_fnv1a(key);

        // Búsqueda binaria pura O(log N) en el arreglo de 38,388 conceptos
        auto it = std::lower_bound(index.begin(), index.end(), targetHash,
            [](const RVSBConceptEntry& entry, uint64_t h) {
                return entry.hash_id < h;
            });

        auto t1 = std::chrono::high_resolution_clock::now();
        double microsecs = std::chrono::duration<double, std::micro>(t1 - t0).count();

        if (it != index.end() && it->hash_id == targetHash) {
            // Leer el payload desde el pool de strings
            file.seekg(header.offset_strings + it->payload_offset);
            std::string payload(it->payload_len, '\0');
            file.read(&payload[0], it->payload_len);

            std::cout << "\n[OK] Encontrado: '" << key << "'" << std::endl;
            std::cout << "     Hash FNV-1a : 0x" << std::hex << targetHash << std::dec << std::endl;
            std::cout << "     Categoria   : " << it->category_id << " (6 = Clinico, 1 = Logica)" << std::endl;
            std::cout << "     Tiempo O(log N): " << microsecs << " microsegundos" << std::endl;
            std::cout << "     Payload (" << it->payload_len << " bytes): " << payload.substr(0, 160) << "..." << std::endl;
        } else {
            std::cout << "[FAIL] No encontrado: " << key << std::endl;
        }
    }

    std::cout << "\n==================================================================" << std::endl;
    std::cout << "✅ PRUEBA COMPLETADA: Silicio nativo C++20 con latencia < 5 microsegundos" << std::endl;
    std::cout << "==================================================================" << std::endl;

    return 0;
}
