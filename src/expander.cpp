#include "expander.hpp"

#include <glob.h>
#include <unistd.h>

#include <cctype>
#include <cstdlib>


namespace msh {
    namespace {
        bool is_var_start(char ch) {
            return std::isalpha(static_cast<unsigned char>(ch)) || ch == '_';
        }

        bool is_var_char(char ch) {
            return std::isalnum(static_cast<unsigned char>(ch)) || ch == '_';
        }

        std::string lookup_var(const std::string& name, int last_status) {
            if (name == "?") {
                return std::to_string(last_status);
            }
            if (name == "$") {
                return std::to_string(static_cast<long>(getpid()));
            }
            const char* val = std::getenv(name.c_str());
            return val ? std::string(val) : std::string();
        }

        std::string expand_variables(const std::string& text, int last_status) {
            std::string out;
            out.reserve(text.size());

            for (std::size_t i = 0; i < text.size(); ++i) {
                if (text[i] != '$') {
                    out.push_back(text[i]);
                    continue;
                }
                if (i + 1 >= text.size()) {
                    out.push_back('$');
                    continue;
                }

                char next = text[i + 1];
                if (next == '?' || next == '$') {
                    out += lookup_var(std::string(1, next), last_status);
                    ++i;
                    continue;
                }

                if (next == '{') {
                    std::size_t close = text.find('}', i + 2);
                    if (close != std::string::npos && close > i + 2) {
                        std::string name = text.substr(i + 2, close - (i + 2));
                        bool valid = (name == "?" || name == "$");
                        if (!valid && is_var_start(name[0])) {
                            valid = true;
                            for (std::size_t k = 1; k < name.size(); ++k) {
                                if (!is_var_char(name[k])) {
                                    valid = false;
                                    break;
                                }
                            }
                        }
                        if (valid) {
                            out += lookup_var(name, last_status);
                            i = close;
                            continue;
                        }
                    }
                    out.push_back('$');
                    continue;
                }

                if (is_var_start(next)) {
                    std::size_t end = i + 2;
                    while (end < text.size() && is_var_char(text[end])) {
                        ++end;
                    }
                    out += lookup_var(text.substr(i + 1, end - (i + 1)), last_status);
                    i = end - 1;
                    continue;
                }

                out.push_back('$');
            }

            return out;
        }

        std::string apply_tilde(const Word& word, std::size_t part_index, const std::string& text) {
            if (part_index != 0) {
                return text;
            }
            if (word.parts[0].quote != QuoteMode::Unquoted) {
                return text;
            }
            if (text == "~" && word.parts.size() == 1) {
                const char* home = std::getenv("HOME");
                return home ? std::string(home) : text;
            }
            if (text.rfind("~/", 0) == 0) {
                const char* home = std::getenv("HOME");
                if (home) {
                    return std::string(home) + text.substr(1);
                }
            }
            return text;
        }

        struct ExpandedField {
            std::string text;
            std::vector<bool> unquoted_mask;
        };

        void glob_field(const ExpandedField& field, std::vector<std::string>& out_args) {
            bool has_unquoted_glob = false;
            for (std::size_t i = 0; i < field.text.size(); ++i) {
                if (field.unquoted_mask[i]) {
                    char ch = field.text[i];
                    if (ch == '*' || ch == '?' || ch == '[') {
                        has_unquoted_glob = true;
                        break;
                    }
                }
            }

            if (!has_unquoted_glob) {
                out_args.push_back(field.text);
                return;
            }

            std::string pattern;
            pattern.reserve(field.text.size() + 8);
            for (std::size_t i = 0; i < field.text.size(); ++i) {
                char ch = field.text[i];
                if (!field.unquoted_mask[i] && (ch == '*' || ch == '?' || ch == '[' || ch == '\\')) {
                    pattern.push_back('\\');
                }
                pattern.push_back(ch);
            }

            glob_t glob_result{};
            int rc = glob(pattern.c_str(), 0, nullptr, &glob_result);
            if (rc == 0 && glob_result.gl_pathc > 0) {
                for (std::size_t i = 0; i < glob_result.gl_pathc; ++i) {
                    out_args.emplace_back(glob_result.gl_pathv[i]);
                }
            } else {
                out_args.push_back(field.text);
            }
            globfree(&glob_result);
        }
    }

    std::string Expander::expand_word(const Word& word, int last_status) {
        std::string out;
        for (std::size_t idx = 0; idx < word.parts.size(); ++idx) {
            const WordPart& part = word.parts[idx];
            if (part.quote == QuoteMode::Single) {
                out += part.text;
            } else {
                std::string expanded = apply_tilde(word, idx, part.text);
                expanded = expand_variables(expanded, last_status);
                out += expanded;
            }
        }
        return out;
    }

    std::vector<std::string> Expander::expand_words(const std::vector<Word>& words, int last_status) {
        std::vector<std::string> args;

        for (const Word& word : words) {
            std::string combined;
            std::vector<bool> unquoted_mask;

            for (std::size_t idx = 0; idx < word.parts.size(); ++idx) {
                const WordPart& part = word.parts[idx];
                if (part.quote == QuoteMode::Single) {
                    combined += part.text;
                    unquoted_mask.insert(unquoted_mask.end(), part.text.size(), false);
                } else if (part.quote == QuoteMode::Double) {
                    std::string expanded = expand_variables(part.text, last_status);
                    combined += expanded;
                    unquoted_mask.insert(unquoted_mask.end(), expanded.size(), false);
                } else {
                    std::string expanded = apply_tilde(word, idx, part.text);
                    expanded = expand_variables(expanded, last_status);
                    combined += expanded;
                    unquoted_mask.insert(unquoted_mask.end(), expanded.size(), true);
                }
            }

            if (combined.empty()) {
                if (word.has_quotes) {
                    args.emplace_back();
                }
                continue;
            }

            std::vector<ExpandedField> fields;
            ExpandedField current;
            bool in_field = word.has_quotes;

            for (std::size_t i = 0; i < combined.size(); ++i) {
                char ch = combined[i];
                if (unquoted_mask[i] && (ch == ' ' || ch == '\t' || ch == '\n')) {
                    if (!current.text.empty()) {
                        fields.push_back(std::move(current));
                        current = ExpandedField{};
                        in_field = false;
                    }
                } else {
                    current.text.push_back(ch);
                    current.unquoted_mask.push_back(unquoted_mask[i]);
                    in_field = true;
                }
            }
            if (!current.text.empty() || (in_field && word.has_quotes && fields.empty())) {
                fields.push_back(std::move(current));
            }

            for (const ExpandedField& field : fields) {
                glob_field(field, args);
            }
        }
        return args;
    }
}