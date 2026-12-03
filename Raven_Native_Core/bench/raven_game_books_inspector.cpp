#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include <cctype>

struct BookEntry {
    std::string id;
    std::string title;
    std::string creator;
    std::string year;
    long long downloads = 0;
    std::string track;
    std::string project;
};

static std::string to_lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

static std::string extract_json_str(const std::string& line, const std::string& key) {
    std::string pattern = "\"" + key + "\": \"";
    auto pos = line.find(pattern);
    if (pos == std::string::npos) return "";
    pos += pattern.size();
    std::string out;
    for (size_t i = pos; i < line.size(); ++i) {
        if (line[i] == '\\' && i + 1 < line.size()) {
            out.push_back(line[i + 1]);
            ++i;
        } else if (line[i] == '"') {
            break;
        } else {
            out.push_back(line[i]);
        }
    }
    return out;
}

static long long extract_json_int(const std::string& line, const std::string& key) {
    std::string pattern = "\"" + key + "\": ";
    auto pos = line.find(pattern);
    if (pos == std::string::npos) return 0;
    pos += pattern.size();
    long long val = 0;
    bool neg = false;
    if (pos < line.size() && line[pos] == '-') { neg = true; ++pos; }
    while (pos < line.size() && std::isdigit(static_cast<unsigned char>(line[pos]))) {
        val = val * 10 + (line[pos] - '0');
        ++pos;
    }
    return neg ? -val : val;
}

int main() {
    std::ifstream in("./06_Data_Engine\\raven_open_library_catalog.json");
    if (!in) return 1;

    std::map<std::string, std::vector<BookEntry>> by_project;
    std::vector<BookEntry> pure_gamedev;
    BookEntry cur;
    bool in_obj = false;
    std::string line;

    while (std::getline(in, line)) {
        if (line.find("    {") == 0) {
            cur = BookEntry{};
            in_obj = true;
        } else if (in_obj && line.find("    }") == 0) {
            in_obj = false;
            if (cur.track.find("Motores 3D") != std::string::npos ||
                cur.project.find("TEORIA_JUEGOS") != std::string::npos ||
                cur.project.find("APRENDIZAJE_REFUERZO") != std::string::npos) {
                by_project[cur.project].push_back(cur);
            }
            std::string tl = to_lower(cur.title);
            if (tl.find("game engine") != std::string::npos ||
                tl.find("game development") != std::string::npos ||
                tl.find("game programming") != std::string::npos ||
                tl.find("game design") != std::string::npos ||
                tl.find("3d game") != std::string::npos ||
                tl.find("directx") != std::string::npos ||
                tl.find("opengl") != std::string::npos ||
                tl.find("vulkan") != std::string::npos ||
                tl.find("shader") != std::string::npos ||
                tl.find("unreal engine") != std::string::npos ||
                tl.find("unity 3d") != std::string::npos ||
                tl.find("unity game") != std::string::npos ||
                tl.find("ray tracing") != std::string::npos ||
                tl.find("collision detection") != std::string::npos ||
                tl.find("game ai") != std::string::npos ||
                tl.find("artificial intelligence for games") != std::string::npos) {
                pure_gamedev.push_back(cur);
            }
        } else if (in_obj) {
            if (line.find("\"identifier\":") != std::string::npos) cur.id = extract_json_str(line, "identifier");
            else if (line.find("\"title\":") != std::string::npos) cur.title = extract_json_str(line, "title");
            else if (line.find("\"creator\":") != std::string::npos) cur.creator = extract_json_str(line, "creator");
            else if (line.find("\"year\":") != std::string::npos) cur.year = extract_json_str(line, "year");
            else if (line.find("\"downloads\":") != std::string::npos) cur.downloads = extract_json_int(line, "downloads");
            else if (line.find("\"track\":") != std::string::npos) cur.track = extract_json_str(line, "track");
            else if (line.find("\"project_target\":") != std::string::npos) cur.project = extract_json_str(line, "project_target");
        }
    }

    int total_proj = 0;
    std::cout << "=== DESGLOSE POR PROYECTO EN TRACK 05 (MOTORES 3D / JUEGOS) + TEORIA DE JUEGOS + RL ===\n";
    for (auto& kv : by_project) {
        total_proj += static_cast<int>(kv.second.size());
        std::cout << "  * " << kv.first << ": " << kv.second.size() << " libros\n";
    }
    std::cout << "  TOTAL EN ESTOS PROYECTOS: " << total_proj << " libros\n";
    std::cout << "  LIBROS CON TITULO EXPLICITO DE CREACION DE VIDEOJUEGOS / APIS GRAFICAS: " << pure_gamedev.size() << " libros\n\n";

    std::sort(pure_gamedev.begin(), pure_gamedev.end(), [](const BookEntry& a, const BookEntry& b) {
        return a.downloads > b.downloads;
    });

    std::cout << "=== TOP 30 LIBROS EXPLICITOS DE CREACION DE VIDEOJUEGOS, MOTORES 3D, OPENGL/VULKAN/DIRECTX Y GAME DESIGN ===\n";
    for (size_t i = 0; i < std::min<size_t>(30, pure_gamedev.size()); ++i) {
        const auto& b = pure_gamedev[i];
        std::cout << (i + 1) << ". [" << b.id << "] \"" << b.title << "\" (" << b.creator << ", " << b.year
                  << ") | dl=" << b.downloads << " | " << b.project << "\n";
    }
    return 0;
}
