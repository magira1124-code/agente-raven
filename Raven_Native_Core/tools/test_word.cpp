#include <iostream>
#include "raven_bpe_tokenizer.hpp"

int main() {
    Raven::Tokenizer::RavenBpeTokenizer tok;
    tok.load_binary("./01_Arena_y_Cerebro/raven_vocab_65k.bin");

    std::string text = "PARACETAMOL";
    auto tokens = tok.encode(text, true);
    std::cout << "Word: " << text << " -> Tokens count: " << tokens.size() << "\n";
    for (auto t : tokens) {
        std::cout << "  Token ID: " << t << "\n";
    }
    return 0;
}
