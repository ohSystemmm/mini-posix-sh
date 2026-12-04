#include "parser.hpp"


namespace msh {
    namespace {
        bool is_redirection(TokenKind kind) {
            return kind == TokenKind::RedirectIn || kind == TokenKind::RedirectOut || kind == TokenKind::RedirectAppend || kind == TokenKind::RedirectDupOut;
        }

        const char* token_label(TokenKind kind) {
            switch (kind) {
                case TokenKind::Word:
                    return "word";
                case TokenKind::Pipe:
                    return "|";
                case TokenKind::AndIf:
                    return "&&";
                case TokenKind::OrIf:
                    return "||";
                case TokenKind::Semi:
                    return ";";
                case TokenKind::Amp:
                    return "&";
                case TokenKind::RedirectIn:
                    return "<";
                case TokenKind::RedirectOut:
                    return ">";
                case TokenKind::RedirectAppend:
                    return ">>";
                case TokenKind::RedirectDupOut:
                    return ">&";
            }
            return "token";
        }

        Redirection::Type to_redir_type(TokenKind kind) {
            switch (kind) {
                case TokenKind::RedirectIn:
                    return Redirection::Type::Input;
                case TokenKind::RedirectOut:
                    return Redirection::Type::OutputTrunc;
                case TokenKind::RedirectAppend:
                    return Redirection::Type::OutputAppend;
                case TokenKind::RedirectDupOut:
                    return Redirection::Type::DupOutput;
                default:
                    return Redirection::Type::OutputTrunc;
            }
        }

        std::string trim_range(const std::string& raw, std::size_t start, std::size_t end) {
            if (start >= raw.size() || end <= start) {
                return {};
            }
            if (end > raw.size()) {
                end = raw.size();
            }
            while (start < end && (raw[start] == ' ' || raw[start] == '\t')) {
                ++start;
            }
            while (end > start && (raw[end - 1] == ' ' || raw[end - 1] == '\t')) {
                --end;
            }
            return raw.substr(start, end - start);
        }

        bool parse_simple_command(const std::vector<Token>& tokens, std::size_t& pos, SimpleCommand& out_cmd, std::string& out_error) {
            while (pos < tokens.size()) {
                const Token& tok = tokens[pos];
                if (tok.kind == TokenKind::Word) {
                    out_cmd.words.push_back(tok.word);
                    ++pos;
                } else if (is_redirection(tok.kind)) {
                    if (pos + 1 >= tokens.size() || tokens[pos + 1].kind != TokenKind::Word) {
                        out_error = std::string("syntax error: expected target after '") + token_label(tok.kind) + "'";
                        return false;
                    }
                    Redirection redir;
                    redir.fd = tok.fd_hint;
                    redir.type = to_redir_type(tok.kind);
                    redir.target = tokens[pos + 1].word;
                    out_cmd.redirections.push_back(std::move(redir));
                    pos += 2;
                } else {
                    break;
                }
            }

            if (out_cmd.words.empty() && out_cmd.redirections.empty()) {
                if (pos < tokens.size()) {
                    out_error = std::string("syntax error near unexpected token '") + token_label(tokens[pos].kind) + "'";
                } else {
                    out_error = "syntax error: unexpected end of command";
                }
                return false;
            }
            return true;
        }
    }

    ParseResult Parser::parse(const std::vector<Token>& tokens, const std::string& raw_input) {
        ParseResult result;
        if (tokens.empty()) {
            return result;
        }

        std::size_t pos = 0;
        while (pos < tokens.size()) {
            Pipeline pipeline;
            const std::size_t pipeline_start = tokens[pos].start_pos;

            SimpleCommand first_cmd;
            if (!parse_simple_command(tokens, pos, first_cmd, result.error)) {
                result.ok = false;
                return result;
            }
            pipeline.commands.push_back(std::move(first_cmd));

            while (pos < tokens.size() && tokens[pos].kind == TokenKind::Pipe) {
                ++pos;
                if (pos >= tokens.size()) {
                    result.ok = false;
                    result.error = "syntax error: expected command after '|'";
                    return result;
                }
                SimpleCommand next_cmd;
                if (!parse_simple_command(tokens, pos, next_cmd, result.error)) {
                    result.ok = false;
                    return result;
                }
                pipeline.commands.push_back(std::move(next_cmd));
            }

            const std::size_t pipeline_end = tokens[pos - 1].end_pos;
            pipeline.display_text = trim_range(raw_input, pipeline_start, pipeline_end);

            CommandEntry entry;
            entry.pipeline = std::move(pipeline);

            if (pos < tokens.size()) {
                TokenKind sep = tokens[pos].kind;
                if (sep == TokenKind::Amp) {
                    entry.pipeline.background = true;
                    entry.pipeline.display_text += " &";
                    entry.next_connector = Connector::Sequence;
                    ++pos;
                    result.commands.push_back(std::move(entry));
                    if (pos >= tokens.size()) {
                        break;
                    }
                    continue;
                }
                if (sep == TokenKind::Semi) {
                    entry.next_connector = Connector::Sequence;
                    ++pos;
                    result.commands.push_back(std::move(entry));
                    if (pos >= tokens.size()) {
                        break;
                    }
                    continue;
                }
                if (sep == TokenKind::AndIf || sep == TokenKind::OrIf) {
                    entry.next_connector = (sep == TokenKind::AndIf) ? Connector::And : Connector::Or;
                    ++pos;
                    result.commands.push_back(std::move(entry));
                    if (pos >= tokens.size()) {
                        result.ok = false;
                        result.error = std::string("syntax error: expected command after '") + token_label(sep) + "'";
                        return result;
                    }
                    continue;
                }

                result.ok = false;
                result.error = std::string("syntax error near unexpected token '") + token_label(sep) + "'";
                return result;
            }

            result.commands.push_back(std::move(entry));
        }
        return result;
    }
}