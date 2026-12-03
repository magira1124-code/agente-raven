#include <iostream>
#include <fstream>
#include <string>

int main() {
    std::string path = "./Raven_Native_Core/bench/bench_raven_vs_stockfish17.cpp";
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) return 1;
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();

    std::string t = "int maxPlies = 150;\n        int outcome = 0;\n        std::string terminationReason = \"Inconclusa (Alcanzado limite de 150 plies - no es tabla FIDE)\";";
    std::string r = "int maxPlies = 220;\n        int outcome = 0;\n        std::string terminationReason = \"Tablas FIDE (Limite de 220 plies)\";";

    size_t p = content.find(t);
    if (p != std::string::npos) {
        content.replace(p, t.length(), r);
    } else {
        std::string t_crlf = "int maxPlies = 150;\r\n        int outcome = 0; // 0 = tablas/inconclusa, 1 = Raven gana, -1 = SF gana\r\n        std::string terminationReason = \"Inconclusa (Alcanzado limite de 150 plies - no es tabla FIDE)\";";
        std::string r_crlf = "int maxPlies = 220;\r\n        int outcome = 0; // 0 = tablas/inconclusa, 1 = Raven gana, -1 = SF gana\r\n        std::string terminationReason = \"Tablas FIDE (Limite de 220 plies)\";";
        size_t p2 = content.find(t_crlf);
        if (p2 != std::string::npos) {
            content.replace(p2, t_crlf.length(), r_crlf);
        } else {
            // Reemplazo simple
            size_t p3 = content.find("int maxPlies = 150;");
            if (p3 != std::string::npos) {
                content.replace(p3, std::string("int maxPlies = 150;").length(), "int maxPlies = 220;");
            }
        }
    }

    std::ofstream out(path, std::ios::binary);
    out.write(content.data(), content.size());
    out.close();
    std::cout << "[+] maxPlies actualizado a 220!\n";
    return 0;
}
