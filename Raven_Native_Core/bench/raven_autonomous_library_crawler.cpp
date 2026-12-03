// ============================================================================
// RAVEN SOVEREIGN SUITE — AUTONOMOUS 30-MINUTE CRAWLER & CURRICULUM EXPANDER (C++20)
// ----------------------------------------------------------------------------
// Continuously indexes open-access technical books, manuals, and papers from Archive.org
// across all major computer science, hacking, systems, kernels, compilers, graphics,
// and database disciplines for 30 minutes.
//
// Complies with Sovereign Directives:
//   - C++20 Pure, Zero External Dependencies (WinHTTP + ISO C++ STL)
//   - Cumulative preservation of all previously indexed catalog entries
//   - Persistence to raven_open_library_catalog.json and .md
//   - Memory episodic commit to raven_learned_knowledge.json
// ============================================================================

#include "curriculum/ArchiveOrgCurriculumEngine.hpp"

#include <chrono>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <set>
#include <string>
#include <thread>
#include <vector>

struct CuratedEntry {
    std::string identifier;
    std::string title;
    std::string creator;
    std::string year;
    int downloads = 0;
    std::string track;
    std::string project_target;
    std::string archive_url;
};

struct QueryTarget {
    std::string query;
    std::string track;
    std::string project_target;
};

std::string escapeJson(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '"') out += "\\\"";
        else if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else out += c;
    }
    return out;
}

void loadExistingCatalog(const std::string& jsonPath, std::vector<CuratedEntry>& catalog, std::set<std::string>& seenIds) {
    std::ifstream jin(jsonPath);
    if (!jin.is_open()) return;

    std::string line;
    CuratedEntry current;
    bool inBook = false;

    while (std::getline(jin, line)) {
        if (line.find("    {") != std::string::npos) {
            current = CuratedEntry();
            inBook = true;
        } else if (line.find("    }") != std::string::npos) {
            if (inBook && !current.identifier.empty()) {
                if (seenIds.find(current.identifier) == seenIds.end()) {
                    seenIds.insert(current.identifier);
                    catalog.push_back(current);
                }
            }
            inBook = false;
        } else if (inBook) {
            auto extractStr = [&](const std::string& key) -> std::string {
                std::size_t p = line.find("\"" + key + "\": \"");
                if (p != std::string::npos) {
                    std::size_t start = p + key.size() + 5;
                    std::size_t end = line.rfind("\"");
                    if (end > start) return line.substr(start, end - start);
                }
                return "";
            };
            if (line.find("\"identifier\":") != std::string::npos) current.identifier = extractStr("identifier");
            else if (line.find("\"title\":") != std::string::npos) current.title = extractStr("title");
            else if (line.find("\"creator\":") != std::string::npos) current.creator = extractStr("creator");
            else if (line.find("\"year\":") != std::string::npos) current.year = extractStr("year");
            else if (line.find("\"track\":") != std::string::npos) current.track = extractStr("track");
            else if (line.find("\"project_target\":") != std::string::npos) current.project_target = extractStr("project_target");
            else if (line.find("\"archive_url\":") != std::string::npos) current.archive_url = extractStr("archive_url");
            else if (line.find("\"downloads\":") != std::string::npos) {
                std::size_t p = line.find("\"downloads\": ");
                if (p != std::string::npos) {
                    current.downloads = std::atoi(line.c_str() + p + 13);
                }
            }
        }
    }
    jin.close();
}

void persistCatalog(const std::vector<CuratedEntry>& catalog, const std::string& jsonPath, const std::string& mdPath) {
    // 1. JSON Persistence
    std::ofstream jout(jsonPath);
    if (jout.is_open()) {
        jout << "{\n  \"catalog_version\": \"2.1\",\n";
        jout << "  \"total_books\": " << catalog.size() << ",\n";
        jout << "  \"last_updated\": \"" << std::chrono::system_clock::to_time_t(std::chrono::system_clock::now()) << "\",\n";
        jout << "  \"books\": [\n";
        for (std::size_t i = 0; i < catalog.size(); ++i) {
            const auto& b = catalog[i];
            jout << "    {\n";
            jout << "      \"identifier\": \"" << escapeJson(b.identifier) << "\",\n";
            jout << "      \"title\": \"" << escapeJson(b.title) << "\",\n";
            jout << "      \"creator\": \"" << escapeJson(b.creator) << "\",\n";
            jout << "      \"year\": \"" << escapeJson(b.year) << "\",\n";
            jout << "      \"downloads\": " << b.downloads << ",\n";
            jout << "      \"track\": \"" << escapeJson(b.track) << "\",\n";
            jout << "      \"project_target\": \"" << escapeJson(b.project_target) << "\",\n";
            jout << "      \"archive_url\": \"" << escapeJson(b.archive_url) << "\"\n";
            jout << "    }" << (i + 1 < catalog.size() ? "," : "") << "\n";
        }
        jout << "  ]\n}\n";
        jout.close();
    }

    // 2. Markdown Report
    std::ofstream mout(mdPath);
    if (mout.is_open()) {
        mout << "# Catálogo Soberano de Literatura Técnica — Biblioteca de Raven\n\n";
        mout << "**Total de Obras Indexadas**: `" << catalog.size() << "` libros y manuales técnicos de Archive.org  \n";
        mout << "**Sesión**: Búsqueda autónoma continua de 30 minutos  \n";
        mout << "**Formato**: Cero dependencias externas (`.json` + `.md`)  \n\n";
        mout << "---\n\n";

        std::string currentTrack = "";
        for (std::size_t i = 0; i < catalog.size(); ++i) {
            const auto& b = catalog[i];
            if (b.track != currentTrack) {
                currentTrack = b.track;
                mout << "\n## Track: " << currentTrack << "\n";
                mout << "| # | Título | Autor | Año | Descargas | Proyecto Asignado | Enlace Directo |\n";
                mout << "| :-: | :--- | :--- | :-: | :-: | :--- | :--- |\n";
            }
            mout << "| " << (i + 1) << " | **" << b.title << "** | "
                 << (b.creator.empty() ? "N/D" : b.creator) << " | "
                 << (b.year.empty() ? "N/D" : b.year) << " | "
                 << b.downloads << " | `"
                 << b.project_target << "` | [Archive.org](" << b.archive_url << ") |\n";
        }
        mout.close();
    }
}

int main(int argc, char* argv[]) {
    int durationMinutes = 30;
    if (argc > 1) {
        durationMinutes = std::atoi(argv[1]);
        if (durationMinutes <= 0) durationMinutes = 30;
    }

    int startPage = 13;
    if (argc > 2) {
        startPage = std::atoi(argv[2]);
        if (startPage <= 0) startPage = 13;
    }

    std::cout << "================================================================\n";
    std::cout << "  RAVEN SOVEREIGN SUITE — AUTONOMOUS CRAWLER (" << durationMinutes << " MINUTOS)\n";
    std::cout << "================================================================\n\n";

    std::string jsonPath = "./06_Data_Engine\\raven_open_library_catalog.json";
    std::string mdPath = "./06_Data_Engine\\raven_open_library_catalog.md";

    std::vector<CuratedEntry> catalog;
    std::set<std::string> seenIds;

    // Load existing items to accumulate without data loss
    loadExistingCatalog(jsonPath, catalog, seenIds);
    std::cout << "[INFO] Catálogo previo cargado exitosamente: " << catalog.size() << " obras (" << seenIds.size() << " IDs)\n";

    std::vector<QueryTarget> queries = {
        // Track 1: Hacking, Exploitation & Binary Analysis
        {"title:(\"reverse engineering\" OR \"disassembly\" OR \"binary analysis\") AND mediatype:texts", "1. Hacking & Reversing", "PROYECTO_INGENIERIA_INVERSA_X86"},
        {"title:(\"malware analysis\" OR \"rootkits\" OR \"binary exploitation\") AND mediatype:texts", "1. Hacking & Reversing", "PROYECTO_AUDITORIA_BINARIA_SILICIO"},
        {"title:(\"x86 assembly\" OR \"x86_64 assembly\" OR \"shellcoding\") AND mediatype:texts", "1. Hacking & Reversing", "PROYECTO_DESENSAMBLADOR_NATIVO"},
        {"title:(\"penetration testing\" OR \"network security\" OR \"ethical hacking\") AND mediatype:texts", "1. Hacking & Reversing", "PROYECTO_SEGURIDAD_OFENSIVA_DEFENSIVA"},
        {"title:(\"fuzzing\" OR \"vulnerability research\" OR \"exploit development\") AND mediatype:texts", "1. Hacking & Reversing", "PROYECTO_FUZZING_VULNERABILIDADES"},
        {"title:(\"heap exploitation\" OR \"rop gadget\" OR \"gadget programming\") AND mediatype:texts", "1. Hacking & Reversing", "PROYECTO_EXPLOITATION_DEFENSE_HEAP"},

        // Track 2: Sistemas Operativos, Arquitectura x86_64 & Kernels
        {"title:(\"operating systems\" OR \"kernel development\" OR \"operating system design\") AND mediatype:texts", "2. Sistemas Operativos & Kernel", "PROYECTO_KERNEL_SOBERANO_C20"},
        {"title:(\"windows internals\" OR \"linux kernel\" OR \"bsd kernel\") AND mediatype:texts", "2. Sistemas Operativos & Kernel", "PROYECTO_INTERNALS_WINDOWS_KERNEL"},
        {"title:(\"computer architecture\" OR \"microprocessor\" OR \"x86 architecture\") AND mediatype:texts", "2. Sistemas Operativos & Kernel", "PROYECTO_OPTIMIZACION_HARDWARE_SIMD"},
        {"title:(\"device drivers\" OR \"virtual memory\" OR \"interrupts\") AND mediatype:texts", "2. Sistemas Operativos & Kernel", "PROYECTO_CONTROLADORES_DISCO_MEMORIA"},
        {"title:(\"microkernel\" OR \"seL4\" OR \"real time operating systems\") AND mediatype:texts", "2. Sistemas Operativos & Kernel", "PROYECTO_MICROKERNEL_FORMAL"},

        // Track 3: Compiladores, AST & Virtual Machines
        {"title:(\"compilers\" OR \"compiler construction\" OR \"compiler design\") AND mediatype:texts", "3. Compiladores & Lenguajes", "PROYECTO_COMPILADOR_SINCERODEP"},
        {"title:(\"parsing techniques\" OR \"lexical analysis\" OR \"ast\") AND mediatype:texts", "3. Compiladores & Lenguajes", "PROYECTO_PARSER_AST_ALTA_VELOCIDAD"},
        {"title:(\"virtual machine\" OR \"bytecode\" OR \"jit compiler\") AND mediatype:texts", "3. Compiladores & Lenguajes", "PROYECTO_MAQUINA_VIRTUAL_BYTECODE"},
        {"title:(\"type theory\" OR \"lambda calculus\" OR \"formal verification\") AND mediatype:texts", "3. Compiladores & Lenguajes", "PROYECTO_KERNEL_DEDUCTIVO_CIC"},
        {"title:(\"llvm\" OR \"compiler optimization\" OR \"intermediate representation\") AND mediatype:texts", "3. Compiladores & Lenguajes", "PROYECTO_OPTIMIZADOR_SSA_IR"},

        // Track 4: Criptografía Soberana & Seguridad en Silicio
        {"title:(\"applied cryptography\" OR \"cryptography theory\" OR \"cryptanalysis\") AND mediatype:texts", "4. Criptografía & Cifrado", "PROYECTO_CRIPTOGRAFIA_SOBERANA_C20"},
        {"title:(\"elliptic curve\" OR \"public key cryptography\" OR \"block ciphers\") AND mediatype:texts", "4. Criptografía & Cifrado", "PROYECTO_CURVAS_ELIPTICAS_CHACHA20"},
        {"title:(\"zero knowledge\" OR \"quantum cryptography\" OR \"lattice\") AND mediatype:texts", "4. Criptografía & Cifrado", "PROYECTO_CRIPTOGRAFIA_POST_CUANTICA"},
        {"title:(\"hardware security\" OR \"side channel\" OR \"secure hardware\") AND mediatype:texts", "4. Criptografía & Cifrado", "PROYECTO_BLINDAJE_SILICIO_CONTRA_CANAL_LATERAL"},

        // Track 5: Motores de Videojuegos, Voxel 3D, Físicas & Simulación
        {"title:(\"game engine\" OR \"game engine architecture\" OR \"3d engine\") AND mediatype:texts", "5. Motores 3D & Simulación", "PROYECTO_MOTOR_GRAFICO_SOBERANO"},
        {"title:(\"real time rendering\" OR \"computer graphics\" OR \"ray tracing\") AND mediatype:texts", "5. Motores 3D & Simulación", "PROYECTO_RAYTRACING_SDF_SIMD"},
        {"title:(\"physics engine\" OR \"rigid body dynamics\" OR \"collision detection\") AND mediatype:texts", "5. Motores 3D & Simulación", "PROYECTO_FISICAS_O1_COLISIONES"},
        {"title:(\"voxel\" OR \"procedural generation\" OR \"terrain\") AND mediatype:texts", "5. Motores 3D & Simulación", "PROYECTO_MOTOR_VOXEL_AVX2"},
        {"title:(\"vulkan\" OR \"directx\" OR \"shader programming\") AND mediatype:texts", "5. Motores 3D & Simulación", "PROYECTO_PIPELINE_RENDERIZADO_BAJO_NIVEL"},

        // Track 6: Algoritmos Fundamentales, Estructuras & Matemáticas
        {"title:(\"art of computer programming\" OR \"knuth\") AND mediatype:texts", "6. Algoritmos & Matemáticas", "PROYECTO_BIBLIOTECA_ALGORITMICA_KNUTH"},
        {"title:(\"data structures\" OR \"algorithms\" OR \"algorithm design\") AND mediatype:texts", "6. Algoritmos & Matemáticas", "PROYECTO_ESTRUCTURAS_LOCKFREE_ARENA"},
        {"title:(\"graph algorithms\" OR \"combinatorics\" OR \"discrete mathematics\") AND mediatype:texts", "6. Algoritmos & Matemáticas", "PROYECTO_GRAFOS_OPTIMIZACION"},
        {"title:(\"numerical methods\" OR \"numerical recipes\" OR \"scientific computing\") AND mediatype:texts", "6. Algoritmos & Matemáticas", "PROYECTO_CALCULO_CIENTIFICO_AVX2"},

        // Track 7: Redes P2P, Sistemas Distribuidos & Bases de Datos
        {"title:(\"distributed systems\" OR \"distributed computing\") AND mediatype:texts", "7. Redes & Sistemas Distribuidos", "PROYECTO_SISTEMAS_DISTRIBUIDOS_SOBERANOS"},
        {"title:(\"peer to peer\" OR \"p2p\" OR \"distributed hash table\") AND mediatype:texts", "7. Redes & Sistemas Distribuidos", "PROYECTO_RED_P2P_MESH_DHT"},
        {"title:(\"database internals\" OR \"storage engine\" OR \"lsm tree\") AND mediatype:texts", "7. Redes & Sistemas Distribuidos", "PROYECTO_MOTOR_STORAGE_LSM_SOBERANO"},
        {"title:(\"high performance networking\" OR \"socket programming\" OR \"epoll\") AND mediatype:texts", "7. Redes & Sistemas Distribuidos", "PROYECTO_STACK_SOCKETS_ULTRABAJA_LATENCIA"},

        // Track 8: Inteligencia Artificial, Redes Neuronales & Inferencia de Silicio
        {"title:(\"deep learning\" OR \"neural networks\" OR \"machine learning\") AND mediatype:texts", "8. IA, Modelos & Tensores", "PROYECTO_INFERENCIA_TENSORES_AVX2"},
        {"title:(\"reinforcement learning\" OR \"genetic algorithms\") AND mediatype:texts", "8. IA, Modelos & Tensores", "PROYECTO_APRENDIZAJE_REFUERZO_SILICIO"},
        {"title:(\"model quantization\" OR \"simd optimization\" OR \"avx\") AND mediatype:texts", "8. IA, Modelos & Tensores", "PROYECTO_CUANTIZACION_INT8_INT4"}
    };

    auto startTime = std::chrono::steady_clock::now();
    auto endTime = startTime + std::chrono::minutes(durationMinutes);

    std::cout << "[INFO] Inicio: " << durationMinutes << " minutos programados (Página de arranque: " << startPage << ").\n";
    std::cout << "[INFO] Destinos: " << jsonPath << " y " << mdPath << "\n\n";

    int page = startPage;
    bool keepCrawling = true;
    int initialCount = static_cast<int>(catalog.size());

    while (keepCrawling) {
        for (std::size_t i = 0; i < queries.size(); ++i) {
            auto now = std::chrono::steady_clock::now();
            if (now >= endTime) {
                std::cout << "\n[TIEMPO PROGRAMADO DE " << durationMinutes << " MINUTOS CUMPLIDO] Finalizando sesión autónoma.\n";
                keepCrawling = false;
                break;
            }

            auto elapsedSec = std::chrono::duration_cast<std::chrono::seconds>(now - startTime).count();
            int remSec = static_cast<int>((durationMinutes * 60) - elapsedSec);
            if (remSec < 0) remSec = 0;

            const auto& qTarget = queries[i];
            std::cout << "[Pag " << page << " | " << (i + 1) << "/" << queries.size() << "] "
                      << "(Quedan " << (remSec / 60) << "m " << (remSec % 60) << "s) -> "
                      << qTarget.track << " ... ";

            auto books = raven::curriculum::ArchiveOrgCurriculumEngine::searchBooks(qTarget.query, qTarget.track, 6, page);

            int added = 0;
            for (const auto& b : books) {
                if (seenIds.find(b.identifier) == seenIds.end()) {
                    seenIds.insert(b.identifier);
                    CuratedEntry entry;
                    entry.identifier = b.identifier;
                    entry.title = b.title;
                    entry.creator = b.creator;
                    entry.year = b.year;
                    entry.downloads = b.downloads;
                    entry.track = qTarget.track;
                    entry.project_target = qTarget.project_target;
                    entry.archive_url = "https://archive.org/details/" + b.identifier;

                    catalog.push_back(entry);
                    added++;
                }
            }

            std::cout << "+" << added << " nuevas (Total acumulado: " << catalog.size() << ")\n";
            persistCatalog(catalog, jsonPath, mdPath);

            std::this_thread::sleep_for(std::chrono::milliseconds(1500));
        }

        page++;
    }

    std::cout << "\n================================================================\n";
    std::cout << "  SESIÓN DE 30 MINUTOS FINALIZADA CON ÉXITO                     \n";
    std::cout << "================================================================\n";
    std::cout << " Obras Previas en Catálogo                  : " << initialCount << "\n";
    std::cout << " Nuevas Obras Asimiladas en esta Sesión     : " << (catalog.size() - initialCount) << "\n";
    std::cout << " Total de Libros y Manuales en Biblioteca   : " << catalog.size() << "\n";
    std::cout << " Archivo JSON Persistente                   : " << jsonPath << "\n";
    std::cout << " Catálogo Markdown Detallado                : " << mdPath << "\n";
    std::cout << "================================================================\n";
    return 0;
}
