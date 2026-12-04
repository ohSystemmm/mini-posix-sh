#pragma once

#include "ast.hpp"

#include <string>
#include <vector>


namespace msh {
    class Expander {
        public:
            static std::vector<std::string> expand_words(const std::vector<Word>& words, int last_status);
            static std::string expand_word(const Word& word, int last_status);
    };
}