// ============================================================================
// RAVEN SOVEREIGN SUITE — CATALOG TRACK & BOOK INSPECTOR (C++20 PURE)
// ----------------------------------------------------------------------------
// Extracts exact per-track counts and representative books from the 38,206
// cataloged works in raven_open_library_catalog.json.
// ============================================================================

#include <algorithm>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <string>
#include <vector>

struct BookRecord {
    std::string id;
    std::string title;
    std::string creator;
    std::string year;
    int downloads = 0;
    std::string track;
    std::string target;
};

int main() {
    std::ifstream in("./06_Data_Engine\\raven_open_library_catalog.json", std::ios::binary);
    if (!in.is_open()) {
        std::cerr << "Error opening catalog\n";
        return 1;
    }

    auto extractStr = [](const std::string& l, const std::string& key) -> std::string {
        std::size_t p = l.find("\"" + key + "\": \"");
        if (p != std::string::npos) {
            std::size_t start = p + key.size() + 5;
            std::size_t end = l.rfind("\"");
            if (end > start) return l.substr(start, end - start);
        }
        return "";
    };

    std::vector<BookRecord> books;
    books.reserve(40000);
    std::string line;
    BookRecord cur;
    bool inBook = false;

    while (std::getline(in, line)) {
        if (line.find("    {") != std::string::npos) {
            cur = BookRecord();
            inBook = true;
        } else if (line.find("    }") != std::string::npos) {
            if (inBook && !cur.id.empty()) books.push_back(cur);
            inBook = false;
        } else if (inBook) {
            if (line.find("\"identifier\":") != std::string::npos) cur.id = extractStr(line, "identifier");
            else if (line.find("\"title\":") != std::string::npos) cur.title = extractStr(line, "title");
            else if (line.find("\"creator\":") != std::string::npos) cur.creator = extractStr(line, "creator");
            else if (line.find("\"year\":") != std::string::npos) cur.year = extractStr(line, "year");
            else if (line.find("\"track\":") != std::string::npos) cur.track = extractStr(line, "track");
            else if (line.find("\"project_target\":") != std::string::npos) cur.target = extractStr(line, "project_target");
            else if (line.find("\"downloads\":") != std::string::npos) {
                std::size_t p = line.find("\"downloads\": ");
                if (p != std::string::npos) cur.downloads = std::atoi(line.c_str() + p + 13);
            }
        }
    }

    std::map<std::string, std::vector<BookRecord>> byTrack;
    long long totalDownloads = 0;
    for (const auto& b : books) {
        byTrack[b.track].push_back(b);
        totalDownloads += b.downloads;
    }

    std::cout << "TOTAL_BOOKS=" << books.size() << " | TOTAL_TRACKS=" << byTrack.size()
              << " | TOTAL_DOWNLOADS=" << totalDownloads << "\n";
    std::cout << "------------------------------------------------------------------------\n";

    for (auto& kv : byTrack) {
        auto& vec = kv.second;
        std::sort(vec.begin(), vec.end(), [](const BookRecord& a, const BookRecord& b) {
            return a.downloads > b.downloads;
        });
        std::cout << "TRACK: " << kv.first << " | COUNT: " << vec.size() << "\n";
        int limit = std::min<int>(3, static_cast<int>(vec.size()));
        for (int i = 0; i < limit; ++i) {
            std::string t = vec[i].title;
            if (t.size() > 75) t = t.substr(0, 72) + "...";
            std::cout << "  [" << (i + 1) << "] ID=" << vec[i].id
                      << " | Title=\"" << t << "\""
                      << " | Author=\"" << (vec[i].creator.empty() ? "N/D" : vec[i].creator) << "\""
                      << " | Year=" << (vec[i].year.empty() ? "s/f" : vec[i].year)
                      << " | Downloads=" << vec[i].downloads
                      << " | Target=" << vec[i].target << "\n";
        }
    }
    return 0;
}
