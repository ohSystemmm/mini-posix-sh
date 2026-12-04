#include "lexer.hpp"

#include <cctype>
#include <cstdlib>


namespace msh {
    namespace {
        bool is_whitespace(char ch) {
            return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
        }

        bool is_operator_start(char ch) {
            return ch == '|' || ch == '&' || ch == ';' || ch == '<' || ch == '>';
        }

        void append_part(Word& word, char ch, QuoteMode mode) {
            if (!word.parts.empty() && word.parts.back().quote == mode) {
                word.parts.back().text.push_back(ch);
            } else {
                word.parts.push_back(WordPart{std::string(1, ch), mode});
            }
        }

        void append_part_str(Word& word, const std::string& text, QuoteMode mode) {
            if (text.empty()) {
                return;
            }
            if (!word.parts.empty() && word.parts.back().quote == mode) {
                word.parts.back().text += text;
            } else {
                word.parts.push_back(WordPart{text, mode});
            }
        }

        bool try_parse_fd_prefix(const std::string& input, std::size_t pos, int& out_fd, std::size_t& op_pos) {
            std::size_t cur = pos;
            if (cur >= input.size() || !std::isdigit(static_cast<unsigned char>(input[cur]))) {
                return false;
            }
            while (cur < input.size() && std::isdigit(static_cast<unsigned char>(input[cur]))) {
                ++cur;
            }
            if (cur >= input.size() || (input[cur] != '<' && input[cur] != '>')) {
                return false;
            }
            long val = 0;
            for (std::size_t i = pos; i < cur; ++i) {
                val = val * 10 + (input[i] - '0');
                if (val > 1024) {
                    return false;
                }
            }
            out_fd = static_cast<int>(val);
            op_pos = cur;
            return true;
        }
    }

    LexResult Lexer::tokenize(const std::string& input) {
        LexResult result;
        const std::size_t n = input.size();
        std::size_t i = 0;

        while (i < n) {
            if (is_whitespace(input[i])) {
                ++i;
                continue;
            }

            if (input[i] == '#') {
                while (i < n && input[i] != '\n') {
                    ++i;
                }
                continue;
            }

            int fd_hint = -1;
            std::size_t op_pos = i;
            if (try_parse_fd_prefix(input, i, fd_hint, op_pos)) {
                Token tok;
                tok.start_pos = i;
                tok.fd_hint = fd_hint;
                if (input[op_pos] == '<') {
                    tok.kind = TokenKind::RedirectIn;
                    tok.end_pos = op_pos + 1;
                    i = op_pos + 1;
                } else if (op_pos + 1 < n && input[op_pos + 1] == '>') {
                    tok.kind = TokenKind::RedirectAppend;
                    tok.end_pos = op_pos + 2;
                    i = op_pos + 2;
                } else if (op_pos + 1 < n && input[op_pos + 1] == '&') {
                    tok.kind = TokenKind::RedirectDupOut;
                    tok.end_pos = op_pos + 2;
                    i = op_pos + 2;
                } else {
                    tok.kind = TokenKind::RedirectOut;
                    tok.end_pos = op_pos + 1;
                    i = op_pos + 1;
                }
                result.tokens.push_back(std::move(tok));
                continue;
            }

            if (is_operator_start(input[i])) {
                Token tok;
                tok.start_pos = i;
                char ch = input[i];
                if (ch == '|') {
                    if (i + 1 < n && input[i + 1] == '|') {
                        tok.kind = TokenKind::OrIf;
                        i += 2;
                    } else {
                        tok.kind = TokenKind::Pipe;
                        i += 1;
                    }
                } else if (ch == '&') {
                    if (i + 1 < n && input[i + 1] == '&') {
                        tok.kind = TokenKind::AndIf;
                        i += 2;
                    } else {
                        tok.kind = TokenKind::Amp;
                        i += 1;
                    }
                } else if (ch == ';') {
                    tok.kind = TokenKind::Semi;
                    i += 1;
                } else if (ch == '<') {
                    tok.kind = TokenKind::RedirectIn;
                    tok.fd_hint = 0;
                    i += 1;
                } else if (ch == '>') {
                    if (i + 1 < n && input[i + 1] == '>') {
                        tok.kind = TokenKind::RedirectAppend;
                        tok.fd_hint = 1;
                        i += 2;
                    } else if (i + 1 < n && input[i + 1] == '&') {
                        tok.kind = TokenKind::RedirectDupOut;
                        tok.fd_hint = 1;
                        i += 2;
                    } else {
                        tok.kind = TokenKind::RedirectOut;
                        tok.fd_hint = 1;
                        i += 1;
                    }
                }
                tok.end_pos = i;
                result.tokens.push_back(std::move(tok));
                continue;
            }

            Token tok;
            tok.kind = TokenKind::Word;
            tok.start_pos = i;

            while (i < n && !is_whitespace(input[i]) && !is_operator_start(input[i])) {
                char ch = input[i];
                if (ch == '\'') {
                    tok.word.has_quotes = true;
                    ++i;
                    std::size_t close = input.find('\'', i);
                    if (close == std::string::npos) {
                        result.ok = false;
                        result.error = "syntax error: unterminated single quote";
                        return result;
                    }
                    append_part_str(tok.word, input.substr(i, close - i), QuoteMode::Single);
                    i = close + 1;
                } else if (ch == '"') {
                    tok.word.has_quotes = true;
                    ++i;
                    bool closed = false;
                    while (i < n) {
                        char qch = input[i];
                        if (qch == '"') {
                            closed = true;
                            ++i;
                            break;
                        }
                        if (qch == '\\') {
                            if (i + 1 >= n) {
                                result.ok = false;
                                result.error = "syntax error: unterminated double quote";
                                return result;
                            }
                            char next = input[i + 1];
                            if (next == '\n') {
                                i += 2;
                                continue;
                            }
                            if (next == '"' || next == '\\' || next == '$') {
                                append_part(tok.word, next, QuoteMode::Single);
                                i += 2;
                                continue;
                            }
                            append_part(tok.word, '\\', QuoteMode::Double);
                            append_part(tok.word, next, QuoteMode::Double);
                            i += 2;
                            continue;
                        }
                        append_part(tok.word, qch, QuoteMode::Double);
                        ++i;
                    }
                    if (!closed) {
                        result.ok = false;
                        result.error = "syntax error: unterminated double quote";
                        return result;
                    }
                } else if (ch == '\\') {
                    if (i + 1 >= n) {
                        result.ok = false;
                        result.error = "syntax error: trailing backslash";
                        return result;
                    }
                    char next = input[i + 1];
                    if (next == '\n') {
                        i += 2;
                        continue;
                    }
                    tok.word.has_quotes = true;
                    append_part(tok.word, next, QuoteMode::Single);
                    i += 2;
                } else {
                    append_part(tok.word, ch, QuoteMode::Unquoted);
                    ++i;
                }
            }
            tok.end_pos = i;
            result.tokens.push_back(std::move(tok));
        }
        return result;
    }
}