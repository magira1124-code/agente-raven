#include <iostream>
#include <fstream>
#include <vector>
#include <iomanip>

void inspect(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) { std::cout << "Cannot open: " << path << "\n"; return; }
    f.seekg(0, std::ios::end);
    size_t sz = f.tellg();
    f.seekg(0, std::ios::beg);
    std::vector<char> buf(64, 0);
    f.read(buf.data(), 64);
    std::cout << "File: " << path << " (" << sz << " bytes)\nHeader: ";
    for (int i = 0; i < 32; ++i) {
        if (isprint((unsigned char)buf[i])) std::cout << buf[i];
        else std::cout << "[" << std::hex << (int)(unsigned char)buf[i] << std::dec << "]";
    }
    std::cout << "\n--------------------------------------------------\n";
}

int main() {
    inspect("./01_Arena_y_Cerebro/memory_data/muscle_memory_chess_raw.bin");
    inspect("./01_Arena_y_Cerebro/Raven_Titan_Sovereign.bin");
    inspect("./01_Arena_y_Cerebro/memory_data/Raven_Titan_Sovereign.bin");
    inspect("./Raven_Sovereign_Suite/ecosystem_modules/06_Data_Engine/Corpus_NirvenLabs_CoRaven.bin");
    return 0;
}
