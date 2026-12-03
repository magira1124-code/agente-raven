#include <iostream>
#include <fstream>
#include <vector>
#include <cstring>

int main() {
    std::ifstream file("./01_Arena_y_Cerebro/raven_vocab_65k.bin", std::ios::binary);
    if (!file) return 1;
    char magic[5] = {0};
    file.read(magic, 4);
    uint32_t count = 0;
    file.read(reinterpret_cast<char*>(&count), 4);
    std::cout << "Magic: " << magic << ", Count: " << count << "\n";
    for (uint32_t i = 0; i < 20; ++i) {
        uint16_t id = 0, len = 0;
        file.read(reinterpret_cast<char*>(&id), 2);
        file.read(reinterpret_cast<char*>(&len), 2);
        std::vector<char> str(len + 1, 0);
        file.read(str.data(), len);
        std::cout << "[" << i << "] ID: " << id << " (" << len << " bytes) -> \"" << str.data() << "\"\n";
    }
    return 0;
}
