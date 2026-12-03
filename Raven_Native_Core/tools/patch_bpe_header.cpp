#include <iostream>
#include <fstream>
#include <string>

int main() {
    std::string path = "./01_Arena_y_Cerebro/raven_bpe_tokenizer.hpp";
    std::ifstream in(path, std::ios::binary);
    if (!in) return 1;
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();

    // 1. Reemplazar declaracion de clase y unordered_map
    std::string target1 = "    class RavenBpeTokenizer {\r\n    private:\r\n        std::unordered_map<std::string, uint16_t> vocab_;";
    std::string repl1 = 
        "    struct TransparentStringHash {\r\n"
        "        using is_transparent = void;\r\n"
        "        size_t operator()(std::string_view sv) const noexcept {\r\n"
        "            uint64_t hash = 14695981039346656037ULL;\r\n"
        "            for (char c : sv) {\r\n"
        "                hash ^= static_cast<uint8_t>(c);\r\n"
        "                hash *= 1099511628211ULL;\r\n"
        "            }\r\n"
        "            return static_cast<size_t>(hash);\r\n"
        "        }\r\n"
        "    };\r\n\r\n"
        "    class RavenBpeTokenizer {\r\n"
        "    private:\r\n"
        "        std::unordered_map<std::string, uint16_t, TransparentStringHash, std::equal_to<>> vocab_;";

    size_t pos1 = content.find(target1);
    if (pos1 == std::string::npos) {
        // Intentar con \n simple
        target1 = "    class RavenBpeTokenizer {\n    private:\n        std::unordered_map<std::string, uint16_t> vocab_;";
        repl1 = 
            "    struct TransparentStringHash {\n"
            "        using is_transparent = void;\n"
            "        size_t operator()(std::string_view sv) const noexcept {\n"
            "            uint64_t hash = 14695981039346656037ULL;\n"
            "            for (char c : sv) {\n"
            "                hash ^= static_cast<uint8_t>(c);\n"
            "                hash *= 1099511628211ULL;\n"
            "            }\n"
            "            return static_cast<size_t>(hash);\n"
            "        }\n"
            "    };\n\n"
            "    class RavenBpeTokenizer {\n"
            "    private:\n"
            "        std::unordered_map<std::string, uint16_t, TransparentStringHash, std::equal_to<>> vocab_;";
        pos1 = content.find(target1);
    }

    if (pos1 != std::string::npos) {
        content.replace(pos1, target1.length(), repl1);
        std::cout << "[+] Reemplazada declaracion de hash transparente.\n";
    } else {
        std::cerr << "[-] No se encontro target1\n";
        return 1;
    }

    // 2. Reemplazar std::string sub(text.substr(i, len));
    std::string target2 = "std::string sub(text.substr(i, len));";
    std::string repl2 = "std::string_view sub(text.data() + i, len);";
    size_t pos2 = content.find(target2);
    if (pos2 != std::string::npos) {
        content.replace(pos2, target2.length(), repl2);
        std::cout << "[+] Reemplazado sub(text.substr) por string_view zero-alloc.\n";
    } else {
        std::cerr << "[-] No se encontro target2\n";
        return 1;
    }

    std::ofstream out(path, std::ios::binary);
    if (!out) return 1;
    out.write(content.data(), content.size());
    out.close();

    std::cout << "[+] raven_bpe_tokenizer.hpp actualizado con exito.\n";
    return 0;
}
