#pragma once

#include "ast.hpp"

#include <string>
#include <vector>


namespace msh {
    enum class TokenKind {
        Word,
        Pipe,            // |
        AndIf,           // &&
        OrIf,            // ||
        Semi,            // ;
        Amp,             // &
        RedirectIn,      // [n]<
        RedirectOut,     // [n]>
        RedirectAppend,  // [n]>>
        RedirectDupOut,  // [n]>&
    };

    struct Token {
        TokenKind kind = TokenKind::Word;
        Word word;
        int fd_hint = -1;
        std::size_t start_pos = 0;
        std::size_t end_pos = 0;
    };

    struct LexResult {
        bool ok = true;
        std::string error;
        std::vector<Token> tokens;
    };

    class Lexer {
        public:
            static LexResult tokenize(const std::string& input);
    };
}