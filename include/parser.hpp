#pragma once

#include "ast.hpp"
#include "lexer.hpp"

#include <string>
#include <vector>


namespace msh {
    struct ParseResult {
        bool ok = true;
        std::string error;
        CommandList commands;
    };

    class Parser {
        public:
            static ParseResult parse(const std::vector<Token>& tokens, const std::string& raw_input);
    };
}