// ============================================================================
// RAVEN KNOWLEDGE VAULT — CLI READER C++20 (ZERO-COPY BINARY MMAP / SEEK)
// Abre raven_knowledge_vault.bin directamente y resuelve la clave en O(log N)
// ============================================================================

#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <chrono>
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

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cout << "{\"error\": \"Uso: raven_vault_reader_cli.exe <clave>\"}" << std::endl;
        return 1;
    }

    std::string key = argv[1];
    std::string vaultPath = "06_Data_Engine/raven_knowledge_vault.bin";
    if (!std::ifstream(vaultPath).good()) {
        vaultPath = "raven_knowledge_vault.bin";
    }
    if (!std::ifstream(vaultPath).good()) {
        vaultPath = "./06_Data_Engine/raven_knowledge_vault.bin";
    }
    
    std::ifstream file(vaultPath, std::ios::binary);
    if (!file) {
        std::cout << "{\"error\": \"No se pudo abrir raven_knowledge_vault.bin\"}" << std::endl;
        return 1;
    }

    RVSBHeader header{};
    file.read(reinterpret_cast<char*>(&header), sizeof(RVSBHeader));
    if (header.magic != RVSB_MAGIC) {
        std::cout << "{\"error\": \"Magic bytes invalidos en vault\"}" << std::endl;
        return 1;
    }

    // Cargar indice de conceptos (1.19 MB)
    file.seekg(header.offset_concepts);
    std::vector<RVSBConceptEntry> index(header.num_concepts);
    file.read(reinterpret_cast<char*>(index.data()), header.num_concepts * sizeof(RVSBConceptEntry));

    // Búsqueda Binaria O(log N)
    auto t0 = std::chrono::high_resolution_clock::now();
    uint64_t targetHash = compute_fnv1a(key);
    auto it = std::lower_bound(index.begin(), index.end(), targetHash,
        [](const RVSBConceptEntry& e, uint64_t h) { return e.hash_id < h; });

    // Fallback: si no se encontró con la clave exacta, probar con prefijo "archive-"
    if (it == index.end() || it->hash_id != targetHash) {
        uint64_t altHash = compute_fnv1a("archive-" + key);
        it = std::lower_bound(index.begin(), index.end(), altHash,
            [](const RVSBConceptEntry& e, uint64_t h) { return e.hash_id < h; });
    }
    auto t1 = std::chrono::high_resolution_clock::now();
    double microsecs = std::chrono::duration<double, std::micro>(t1 - t0).count();

    if (it != index.end() && (it->hash_id == targetHash || it->hash_id == compute_fnv1a("archive-" + key))) {
        file.seekg(header.offset_strings + it->payload_offset);
        std::string payload(it->payload_len, '\0');
        file.read(&payload[0], it->payload_len);

        std::cout << "{\n"
                  << "  \"found\": true,\n"
                  << "  \"query_key\": \"" << key << "\",\n"
                  << "  \"hash_id\": \"0x" << std::hex << it->hash_id << std::dec << "\",\n"
                  << "  \"category_id\": " << it->category_id << ",\n"
                  << "  \"lookup_microseconds\": " << microsecs << ",\n"
                  << "  \"payload\": " << payload << "\n"
                  << "}" << std::endl;
        return 0;
    } else {
        std::cout << "{\n"
                  << "  \"found\": false,\n"
                  << "  \"query_key\": \"" << key << "\",\n"
                  << "  \"lookup_microseconds\": " << microsecs << "\n"
                  << "}" << std::endl;
        return 0;
    }
}
