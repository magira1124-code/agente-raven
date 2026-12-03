// ============================================================================
// RAVEN SOVEREIGN SUITE — CORPUS GENERATOR & VALIDATION BENCHMARK (C++20 PURE)
// ----------------------------------------------------------------------------
// Compiles 35,831 newly cataloged open-access works into a structured JSONL
// training/retrieval corpus and benchmarks extraction throughput in silicon.
// Pure C++20 | Zero Third-Party Dependencies
// ============================================================================

#include <chrono>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>
#include <cstdint>

struct CatalogBook {
    std::string identifier;
    std::string title;
    std::string creator;
    std::string year;
    int downloads = 0;
    std::string track;
    std::string project_target;
    std::string archive_url;
};

// Sovereign minimal SHA-256 for integrity verification
class SovereignSHA256 {
private:
    uint32_t state[8];
    uint64_t bitCount;
    uint8_t buffer[64];

    static uint32_t rotr(uint32_t x, uint32_t n) { return (x >> n) | (x << (32 - n)); }
    static uint32_t ch(uint32_t x, uint32_t y, uint32_t z) { return (x & y) ^ (~x & z); }
    static uint32_t maj(uint32_t x, uint32_t y, uint32_t z) { return (x & y) ^ (x & z) ^ (y & z); }
    static uint32_t sig0(uint32_t x) { return rotr(x, 2) ^ rotr(x, 13) ^ rotr(x, 22); }
    static uint32_t sig1(uint32_t x) { return rotr(x, 6) ^ rotr(x, 11) ^ rotr(x, 25); }
    static uint32_t gam0(uint32_t x) { return rotr(x, 7) ^ rotr(x, 18) ^ (x >> 3); }
    static uint32_t gam1(uint32_t x) { return rotr(x, 17) ^ rotr(x, 19) ^ (x >> 10); }

    void transform(const uint8_t block[64]) {
        static const uint32_t K[64] = {
            0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
            0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
            0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
            0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
            0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
            0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
            0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
            0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
        };
        uint32_t W[64];
        for (int t = 0; t < 16; ++t) {
            W[t] = ((uint32_t)block[t * 4] << 24) |
                   ((uint32_t)block[t * 4 + 1] << 16) |
                   ((uint32_t)block[t * 4 + 2] << 8) |
                   ((uint32_t)block[t * 4 + 3]);
        }
        for (int t = 16; t < 64; ++t) {
            W[t] = gam1(W[t - 2]) + W[t - 7] + gam0(W[t - 15]) + W[t - 16];
        }
        uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
        uint32_t e = state[4], f = state[5], g = state[6], h = state[7];
        for (int t = 0; t < 64; ++t) {
            uint32_t T1 = h + sig1(e) + ch(e, f, g) + K[t] + W[t];
            uint32_t T2 = sig0(a) + maj(a, b, c);
            h = g; g = f; f = e; e = d + T1;
            d = c; c = b; b = a; a = T1 + T2;
        }
        state[0] += a; state[1] += b; state[2] += c; state[3] += d;
        state[4] += e; state[5] += f; state[6] += g; state[7] += h;
    }

public:
    SovereignSHA256() {
        state[0] = 0x6a09e667; state[1] = 0xbb67ae85; state[2] = 0x3c6ef372; state[3] = 0xa54ff53a;
        state[4] = 0x510e527f; state[5] = 0x9b05688c; state[6] = 0x1f83d9ab; state[7] = 0x5be0cd19;
        bitCount = 0;
    }
    void update(const uint8_t* data, size_t len) {
        for (size_t i = 0; i < len; ++i) {
            buffer[(bitCount / 8) % 64] = data[i];
            bitCount += 8;
            if ((bitCount / 8) % 64 == 0) transform(buffer);
        }
    }
    std::string finalize() {
        uint64_t totalBits = bitCount;
        uint8_t pad = 0x80;
        update(&pad, 1);
        while ((bitCount / 8) % 64 != 56) {
            uint8_t zero = 0x00;
            update(&zero, 1);
        }
        for (int i = 7; i >= 0; --i) {
            uint8_t b = (totalBits >> (i * 8)) & 0xFF;
            update(&b, 1);
        }
        std::ostringstream oss;
        for (int i = 0; i < 8; ++i) {
            oss << std::hex << std::setfill('0') << std::setw(8) << state[i];
        }
        return oss.str();
    }
};

std::string escapeJson(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 16);
    for (char c : s) {
        if (c == '"') out += "\\\"";
        else if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else if (static_cast<unsigned char>(c) < 32) {}
        else out += c;
    }
    return out;
}

int main() {
    std::string inCatalogPath = "./06_Data_Engine\\raven_open_library_catalog.json";
    std::string outCorpusPath = "./06_Data_Engine\\raven_multidisciplinary_corpus_35k.jsonl";

    std::cout << "====================================================================\n";
    std::cout << "  RAVEN SOVEREIGN SUITE — CORPUS GENERATOR & VALIDATION BENCHMARK\n";
    std::cout << "  Input: " << inCatalogPath << "\n";
    std::cout << "  Output: " << outCorpusPath << "\n";
    std::cout << "====================================================================\n";

    auto t0 = std::chrono::high_resolution_clock::now();

    std::ifstream jin(inCatalogPath, std::ios::binary);
    if (!jin.is_open()) {
        std::cerr << "[ERROR] No se pudo abrir: " << inCatalogPath << "\n";
        return 1;
    }

    std::vector<CatalogBook> books;
    books.reserve(40000);

    std::string line;
    CatalogBook current;
    bool inBook = false;

    auto extractStr = [](const std::string& l, const std::string& key) -> std::string {
        std::size_t p = l.find("\"" + key + "\": \"");
        if (p != std::string::npos) {
            std::size_t start = p + key.size() + 5;
            std::size_t end = l.rfind("\"");
            if (end > start) return l.substr(start, end - start);
        }
        return "";
    };

    while (std::getline(jin, line)) {
        if (line.find("    {") != std::string::npos) {
            current = CatalogBook();
            inBook = true;
        } else if (line.find("    }") != std::string::npos) {
            if (inBook && !current.identifier.empty()) {
                books.push_back(current);
            }
            inBook = false;
        } else if (inBook) {
            if (line.find("\"identifier\":") != std::string::npos) current.identifier = extractStr(line, "identifier");
            else if (line.find("\"title\":") != std::string::npos) current.title = extractStr(line, "title");
            else if (line.find("\"creator\":") != std::string::npos) current.creator = extractStr(line, "creator");
            else if (line.find("\"year\":") != std::string::npos) current.year = extractStr(line, "year");
            else if (line.find("\"track\":") != std::string::npos) current.track = extractStr(line, "track");
            else if (line.find("\"project_target\":") != std::string::npos) current.project_target = extractStr(line, "project_target");
            else if (line.find("\"archive_url\":") != std::string::npos) current.archive_url = extractStr(line, "archive_url");
            else if (line.find("\"downloads\":") != std::string::npos) {
                std::size_t p = line.find("\"downloads\": ");
                if (p != std::string::npos) {
                    current.downloads = std::atoi(line.c_str() + p + 13);
                }
            }
        }
    }
    jin.close();

    auto t_parsed = std::chrono::high_resolution_clock::now();
    double parse_ms = std::chrono::duration<double, std::milli>(t_parsed - t0).count();
    std::cout << "[INFO] " << books.size() << " obras cargadas en memoria en " << parse_ms << " ms.\n";

    // Open output JSONL stream
    std::ofstream out(outCorpusPath, std::ios::binary);
    if (!out.is_open()) {
        std::cerr << "[ERROR] No se pudo crear: " << outCorpusPath << "\n";
        return 1;
    }

    SovereignSHA256 hasher;
    size_t totalBytesWritten = 0;

    for (size_t i = 0; i < books.size(); ++i) {
        const auto& b = books[i];

        // Format: JSONL instruction-tuning / knowledge-retrieval pair
        std::string prompt = "¿Cual es la referencia bibliografica, disciplina y objetivo de implementacion de la obra '" +
                             b.title + "' en la biblioteca de Raven?";
        std::string completion = "La obra '" + b.title + "' (ID Archive.org: " + b.identifier +
                                 "), registrada con autor(es) '" + (b.creator.empty() ? "N/D" : b.creator) +
                                 "' (" + (b.year.empty() ? "s/f" : b.year) + "), pertenece al track '" +
                                 b.track + "'. Su objetivo tecnico asignado es: '" + b.project_target +
                                 "'. Cuenta con " + std::to_string(b.downloads) + " descargas en Archive.org (" +
                                 b.archive_url + ").";

        std::string jsonlEntry = "{\"id\":\"" + escapeJson(b.identifier) +
                                 "\",\"track\":\"" + escapeJson(b.track) +
                                 "\",\"target\":\"" + escapeJson(b.project_target) +
                                 "\",\"prompt\":\"" + escapeJson(prompt) +
                                 "\",\"completion\":\"" + escapeJson(completion) + "\"}\n";

        out.write(jsonlEntry.data(), jsonlEntry.size());
        hasher.update(reinterpret_cast<const uint8_t*>(jsonlEntry.data()), jsonlEntry.size());
        totalBytesWritten += jsonlEntry.size();
    }
    out.close();

    auto t_done = std::chrono::high_resolution_clock::now();
    double total_ms = std::chrono::duration<double, std::milli>(t_done - t0).count();
    double gen_ms = std::chrono::duration<double, std::milli>(t_done - t_parsed).count();

    std::string corpusSha256 = hasher.finalize();

    double mbWritten = static_cast<double>(totalBytesWritten) / (1024.0 * 1024.0);
    double throughput_ops = static_cast<double>(books.size()) / (total_ms / 1000.0);
    double throughput_mbs = mbWritten / (total_ms / 1000.0);

    std::cout << "--------------------------------------------------------------------\n";
    std::cout << "[BENCHMARK CORPUS RESULTADOS EN SILICIO]\n";
    std::cout << "  Obras procesadas      : " << books.size() << "\n";
    std::cout << "  Bytes escritos        : " << totalBytesWritten << " (" << std::fixed << std::setprecision(2) << mbWritten << " MiB)\n";
    std::cout << "  Tiempo parsing JSON   : " << parse_ms << " ms\n";
    std::cout << "  Tiempo generacion     : " << gen_ms << " ms\n";
    std::cout << "  Tiempo total          : " << total_ms << " ms\n";
    std::cout << "  Tasa de procesamiento : " << std::fixed << std::setprecision(2) << throughput_ops << " obras/s\n";
    std::cout << "  Tasa de escritura     : " << std::fixed << std::setprecision(2) << throughput_mbs << " MiB/s\n";
    std::cout << "  SHA-256 Corpus JSONL  : " << corpusSha256 << "\n";
    std::cout << "====================================================================\n";

    return 0;
}
