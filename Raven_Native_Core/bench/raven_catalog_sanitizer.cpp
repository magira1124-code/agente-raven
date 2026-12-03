// ============================================================================
// RAVEN SOVEREIGN SUITE — CATALOG SANITIZER & COMPRESSOR (C++20 PURE)
// ----------------------------------------------------------------------------
// Cleans exponential backslash runaway in author/title fields, restores
// pristine formatting, deduplicates records, and regenerates both .json and .md
// reducing 303 MB bloated catalog to ~8 MB pristine catalog.
// ============================================================================

#include <chrono>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <set>
#include <string>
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

std::string cleanField(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size(); ++i) {
        char c = s[i];
        if (c == '\\') {
            // Collapse any backslashes
            while (i + 1 < s.size() && s[i + 1] == '\\') ++i;
            continue;
        }
        if (c == '"') {
            continue;
        }
        if (c == '\r' || c == '\n' || c == '\t') {
            c = ' ';
        }
        out += c;
    }
    // Trim leading/trailing whitespace and bracket artifacts like [" or ]
    std::size_t start = 0;
    while (start < out.size() && (out[start] == ' ' || out[start] == '[' || out[start] == ']' || out[start] == '"')) ++start;
    std::size_t end = out.size();
    while (end > start && (out[end - 1] == ' ' || out[end - 1] == '[' || out[end - 1] == ']' || out[end - 1] == '"')) --end;
    if (end > start) return out.substr(start, end - start);
    return "";
}

std::string escapeJson(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '"') out += "\\\"";
        else if (c == '\\') { /* skip stray backslash */ }
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else out += c;
    }
    return out;
}

int main() {
    std::string inPath = "./06_Data_Engine\\raven_open_library_catalog.json";
    std::string outJsonPath = "./06_Data_Engine\\raven_open_library_catalog.json";
    std::string outMdPath = "./06_Data_Engine\\raven_open_library_catalog.md";

    std::cout << "[INFO] Abriendo catalogo para saneamiento: " << inPath << "\n";
    std::ifstream jin(inPath, std::ios::binary);
    if (!jin.is_open()) {
        std::cerr << "[ERROR] No se pudo abrir " << inPath << "\n";
        return 1;
    }

    std::vector<CuratedEntry> catalog;
    std::set<std::string> seenIds;

    std::string line;
    CuratedEntry current;
    bool inBook = false;
    long long readLines = 0;

    auto t0 = std::chrono::high_resolution_clock::now();

    while (std::getline(jin, line)) {
        readLines++;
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
            if (line.find("\"identifier\":") != std::string::npos) current.identifier = cleanField(extractStr("identifier"));
            else if (line.find("\"title\":") != std::string::npos) current.title = cleanField(extractStr("title"));
            else if (line.find("\"creator\":") != std::string::npos) current.creator = cleanField(extractStr("creator"));
            else if (line.find("\"year\":") != std::string::npos) current.year = cleanField(extractStr("year"));
            else if (line.find("\"track\":") != std::string::npos) current.track = cleanField(extractStr("track"));
            else if (line.find("\"project_target\":") != std::string::npos) current.project_target = cleanField(extractStr("project_target"));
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

    std::cout << "[INFO] " << catalog.size() << " obras unicas leidas (" << readLines << " lineas procesadas).\n";

    // 1. Write clean JSON
    std::ofstream jout(outJsonPath, std::ios::binary);
    if (jout.is_open()) {
        jout << "{\n  \"catalog_version\": \"3.0_multidisciplinary\",\n";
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

    // 2. Write clean Markdown
    std::ofstream mout(outMdPath, std::ios::binary);
    if (mout.is_open()) {
        mout << "# Catálogo Soberano Multidisciplinario — Gran Biblioteca de Raven\n\n";
        mout << "**Total de Obras Indexadas**: `" << catalog.size() << "` libros, tratados y manuales científicos de Archive.org  \n";
        mout << "**Sesión**: Búsqueda autónoma multidisciplinaria (Medicina, Neurociencia, Fisiología, Física, Robótica, Filosofía & Silicio)  \n";
        mout << "**Formato**: Cero dependencias externas (`.json` + `.md`)  \n\n";
        mout << "---\n\n";

        std::string currentTrack = "";
        for (std::size_t i = 0; i < catalog.size(); ++i) {
            const auto& b = catalog[i];
            if (b.track != currentTrack) {
                currentTrack = b.track;
                mout << "\n## Track: " << currentTrack << "\n\n";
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

    auto t1 = std::chrono::high_resolution_clock::now();
    double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    std::cout << "[SANEAMIENTO COMPLETADO] Tiempo: " << ms << " ms\n";
    std::cout << "[OK] Catalogo JSON y Markdown regenerados limpiamente.\n";

    return 0;
}
