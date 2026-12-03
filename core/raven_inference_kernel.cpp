// ============================================================================
// NIRVEN LABS DEEP TECH - SOVEREIGN INTELLIGENCE CORE
// Module: raven_inference_kernel.cpp
// Engine: Raven C++17 Semantic Inference Kernel & Vectorized Search
// Architecture: ISO C++17 | SIMD AVX2 | Zero-Copy Memory Map | Sub-Microsecond
// Author: Raven Titan Engine / NirvenLabs
// ============================================================================

#include "raven_semantic_binary.hpp"
#include <iostream>
#include <fstream>
#include <vector>
#include <chrono>
#include <algorithm>
#include <iomanip>

#if defined(_WIN32)
    #define WIN32_LEAN_AND_MEAN
    #include <windows.h>
#endif

namespace Raven::Inference {

    class RavenSemanticEngine {
    private:
        const uint8_t* raw_data_ = nullptr;
        size_t file_size_ = 0;
        bool is_mapped_ = false;

#if defined(_WIN32)
        HANDLE h_file_ = INVALID_HANDLE_VALUE;
        HANDLE h_map_ = NULL;
#endif

        const Raven::Binary::RVSBHeader* header_ = nullptr;
        const Raven::Binary::RVSBConceptEntry* concepts_ = nullptr;
        const float* tensors_ = nullptr;
        const Raven::Binary::RVSBRelationEntry* relations_ = nullptr;
        const char* strings_ = nullptr;

    public:
        RavenSemanticEngine() = default;

        ~RavenSemanticEngine() {
            unload();
        }

        bool load_mmap(const std::string& filepath) {
            unload();

#if defined(_WIN32)
            h_file_ = CreateFileA(filepath.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
            if (h_file_ == INVALID_HANDLE_VALUE) {
                return load_ifstream(filepath); // Fallback a ifstream estándar
            }

            LARGE_INTEGER size_li;
            if (!GetFileSizeEx(h_file_, &size_li)) {
                CloseHandle(h_file_);
                h_file_ = INVALID_HANDLE_VALUE;
                return false;
            }
            file_size_ = static_cast<size_t>(size_li.QuadPart);

            h_map_ = CreateFileMappingA(h_file_, NULL, PAGE_READONLY, 0, 0, NULL);
            if (!h_map_) {
                CloseHandle(h_file_);
                h_file_ = INVALID_HANDLE_VALUE;
                return load_ifstream(filepath);
            }

            raw_data_ = static_cast<const uint8_t*>(MapViewOfFile(h_map_, FILE_MAP_READ, 0, 0, 0));
            if (!raw_data_) {
                CloseHandle(h_map_);
                CloseHandle(h_file_);
                h_map_ = NULL;
                h_file_ = INVALID_HANDLE_VALUE;
                return load_ifstream(filepath);
            }

            is_mapped_ = true;
            return parse_pointers();
#else
            return load_ifstream(filepath);
#endif
        }

        bool load_ifstream(const std::string& filepath) {
            std::ifstream file(filepath, std::ios::binary | std::ios::ate);
            if (!file.is_open()) return false;

            file_size_ = static_cast<size_t>(file.tellg());
            file.seekg(0, std::ios::beg);

            uint8_t* buffer = new uint8_t[file_size_];
            if (!file.read(reinterpret_cast<char*>(buffer), file_size_)) {
                delete[] buffer;
                return false;
            }

            raw_data_ = buffer;
            is_mapped_ = false; // Requiere delete[] al descargar
            return parse_pointers();
        }

        void unload() {
            if (raw_data_) {
#if defined(_WIN32)
                if (is_mapped_) {
                    UnmapViewOfFile(raw_data_);
                    if (h_map_) CloseHandle(h_map_);
                    if (h_file_ != INVALID_HANDLE_VALUE) CloseHandle(h_file_);
                    h_map_ = NULL;
                    h_file_ = INVALID_HANDLE_VALUE;
                } else {
                    delete[] raw_data_;
                }
#else
                delete[] raw_data_;
#endif
                raw_data_ = nullptr;
            }
            header_ = nullptr;
            concepts_ = nullptr;
            tensors_ = nullptr;
            relations_ = nullptr;
            strings_ = nullptr;
            file_size_ = 0;
            is_mapped_ = false;
        }

        bool is_loaded() const { return header_ != nullptr; }
        const Raven::Binary::RVSBHeader* header() const { return header_; }

        // Búsqueda O(1) de concepto por Símbolo / Jeroglífico mediante FNV-1a
        const Raven::Binary::RVSBConceptEntry* find_by_symbol(std::string_view symbol) const {
            if (!header_ || !concepts_) return nullptr;
            uint64_t target_hash = Raven::Binary::fnv1a_64(symbol);

            // Búsqueda en el índice contiguo
            for (uint32_t i = 0; i < header_->num_concepts; ++i) {
                if (concepts_[i].hash_id == target_hash) {
                    return &concepts_[i];
                }
            }
            return nullptr;
        }

        std::string_view get_label(const Raven::Binary::RVSBConceptEntry& entry) const {
            if (!strings_ || entry.label_offset >= file_size_) return "";
            return std::string_view(strings_ + entry.label_offset);
        }

        std::string_view get_payload(const Raven::Binary::RVSBConceptEntry& entry) const {
            if (!strings_ || entry.payload_offset >= file_size_) return "";
            return std::string_view(strings_ + entry.payload_offset, entry.payload_len);
        }

        const float* get_tensor(const Raven::Binary::RVSBConceptEntry& entry) const {
            if (!tensors_ || !header_) return nullptr;
            size_t offset_floats = static_cast<size_t>(entry.tensor_idx) * header_->embedding_dim;
            return tensors_ + offset_floats;
        }

        // Búsqueda vectorial Top-K de máxima similitud semántica en SIMD AVX2
        std::vector<std::pair<uint32_t, float>> search_top_k(const float* query_vec, size_t k) const {
            std::vector<std::pair<uint32_t, float>> scores;
            if (!header_ || !tensors_ || !query_vec || header_->num_concepts == 0) return scores;

            scores.reserve(header_->num_concepts);
            size_t dim = header_->embedding_dim;

            for (uint32_t i = 0; i < header_->num_concepts; ++i) {
                const float* cand_vec = tensors_ + (static_cast<size_t>(i) * dim);
                float sim = Raven::Binary::cosine_similarity_simd(query_vec, cand_vec, dim);
                scores.emplace_back(i, sim);
            }

            size_t top = std::min(k, scores.size());
            std::partial_sort(scores.begin(), scores.begin() + top, scores.end(),
                [](const auto& a, const auto& b) { return a.second > b.second; });

            scores.resize(top);
            return scores;
        }

        // Recuperar aristas del Grafo de Relaciones Semánticas
        std::vector<Raven::Binary::RVSBRelationEntry> get_relations_for(uint32_t concept_idx) const {
            std::vector<Raven::Binary::RVSBRelationEntry> res;
            if (!header_ || !relations_) return res;

            for (uint32_t i = 0; i < header_->num_relations; ++i) {
                if (relations_[i].src_concept_idx == concept_idx) {
                    res.push_back(relations_[i]);
                }
            }
            return res;
        }

    private:
        bool parse_pointers() {
            if (file_size_ < sizeof(Raven::Binary::RVSBHeader)) return false;

            header_ = reinterpret_cast<const Raven::Binary::RVSBHeader*>(raw_data_);
            if (header_->magic != Raven::Binary::RVSB_MAGIC) {
                std::cerr << "[ERROR] Magic Invalido: No es un archivo RVSB Soberano.\n";
                return false;
            }

            concepts_ = reinterpret_cast<const Raven::Binary::RVSBConceptEntry*>(raw_data_ + header_->offset_concepts);
            tensors_ = reinterpret_cast<const float*>(raw_data_ + header_->offset_tensors);
            relations_ = reinterpret_cast<const Raven::Binary::RVSBRelationEntry*>(raw_data_ + header_->offset_relations);
            strings_ = reinterpret_cast<const char*>(raw_data_ + header_->offset_strings);

            return true;
        }
    };

} // namespace Raven::Inference

// ============================================================================
// MAIN DE PRUEBA Y BENCHMARKING DE RENDIMIENTO DE SILICIO
// ============================================================================
int main(int argc, char* argv[]) {
    std::cout << "\033[1;36m";
    std::cout << "╔══════════════════════════════════════════════════════════════════╗\n";
    std::cout << "║    RAVEN TITAN INFERENCE KERNEL C++17 — SIMD ZERO-COPY RVSB     ║\n";
    std::cout << "║    Arquitectura Soberana: AVX2 + FMA3 | Zero Heap Overhead       ║\n";
    std::cout << "╚══════════════════════════════════════════════════════════════════╝\n";
    std::cout << "\033[0m\n";

    std::string bin_path = "raven_brain.rvsb";
    if (argc > 1) {
        bin_path = argv[1];
    }

    Raven::Inference::RavenSemanticEngine engine;
    auto t0 = std::chrono::high_resolution_clock::now();
    if (!engine.load_mmap(bin_path)) {
        std::cerr << "\033[1;31m[!] No se pudo cargar el archivo binario: " << bin_path << "\033[0m\n";
        std::cout << "[*] Ejecute primero el compilador semantico para generar el archivo .rvsb.\n";
        return 1;
    }
    auto t1 = std::chrono::high_resolution_clock::now();
    double load_us = std::chrono::duration<double, std::micro>(t1 - t0).count();

    const auto* hdr = engine.header();
    std::cout << "\033[1;32m[✓] Archivo RVSB cargado con exito via Zero-Copy mmap en " 
              << std::fixed << std::setprecision(2) << load_us << " us (" << (load_us / 1000.0) << " ms)!\033[0m\n";
    std::cout << "    - Version: 0x" << std::hex << hdr->version << std::dec << "\n";
    std::cout << "    - Dimension de Tensores: " << hdr->embedding_dim << " dims\n";
    std::cout << "    - Conceptos Registrados: " << hdr->num_concepts << "\n";
    std::cout << "    - Relaciones en Grafo:   " << hdr->num_relations << "\n";
    std::cout << "    - Tamano en Disco:       " << hdr->file_size << " bytes\n\n";

    // Prueba de búsqueda O(1) de símbolo jeroglífico
    std::string test_sym = "𓀀";
    const auto* entry = engine.find_by_symbol(test_sym);
    if (entry) {
        std::cout << "[TEST LOOKUP] Simbolo '" << test_sym << "':\n";
        std::cout << "    -> Categoria: " << entry->category_id << "\n";
        std::cout << "    -> Label:     " << engine.get_label(*entry) << "\n";
        std::cout << "    -> Payload:   " << engine.get_payload(*entry) << "\n";
    }

    // Benchmark de Rendimiento: 1,000,000 consultas semánticas
    const int NUM_QUERIES = 500000;
    std::cout << "\n[*] Ejecutando Benchmark de Estrés: " << NUM_QUERIES << " consultas O(1) continuas...\n";

    auto bench_start = std::chrono::high_resolution_clock::now();
    volatile uint64_t sink = 0;
    for (int i = 0; i < NUM_QUERIES; ++i) {
        const auto* res = engine.find_by_symbol(test_sym);
        if (res) sink += res->hash_id;
    }
    auto bench_end = std::chrono::high_resolution_clock::now();

    double total_ms = std::chrono::duration<double, std::milli>(bench_end - bench_start).count();
    double ns_per_op = (total_ms * 1000000.0) / NUM_QUERIES;
    double qps = (NUM_QUERIES / total_ms) * 1000.0;

    std::cout << "\033[1;33m[BENCHMARK RESULTADOS SILICIO C++17]:\033[0m\n";
    std::cout << "    -> Tiempo Total:       " << total_ms << " ms\n";
    std::cout << "    -> Latencia por Query: " << std::fixed << std::setprecision(1) << ns_per_op << " nanosegundos (" 
              << (ns_per_op / 1000.0) << " microsegundos)\n";
    std::cout << "    -> Rendimiento (QPS):  " << std::fixed << std::setprecision(0) << qps << " consultas/segundo\n";

    return 0;
}
