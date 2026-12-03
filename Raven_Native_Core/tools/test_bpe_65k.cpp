#include <iostream>
#include "raven_bpe_tokenizer.hpp"

int main() {
    Raven::Tokenizer::RavenBpeTokenizer tok;
    bool ok = tok.load_binary("./01_Arena_y_Cerebro/raven_vocab_65k.bin");
    std::cout << "Loaded vocab: " << (ok ? "OK" : "FAIL") << "\n";
    if (!ok) return 1;

    std::string text = "PACIENTE CON DIAGNOSTICO J18.9 TRATADO CON PARACETAMOL Y CEFTRIAXONA. JUGADA e2e4.";
    auto tokens = tok.encode(text, true);

    std::cout << "Original text:   " << text << " (" << text.length() << " bytes)\n";
    std::cout << "Encoded tokens:  " << tokens.size() << " uint16_t (" << tokens.size() * 2 << " bytes)\n";
    std::cout << "Compression:     " << (float)text.length() / (tokens.size() * 2) << "x\n";

    std::string decoded = tok.decode(tokens);
    std::cout << "Decoded match:   " << (text == decoded ? "PERFECT MATCH" : "MISMATCH") << "\n";
    return 0;
}
