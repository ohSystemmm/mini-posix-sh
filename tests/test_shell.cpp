#include "expander.hpp"
#include "lexer.hpp"
#include "parser.hpp"
#include "shell.hpp"

#include <cstdlib>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>


namespace {
    void check(bool cond, const std::string& msg) {
        if (!cond) {
            throw std::runtime_error("Test failed: " + msg);
        }
    }

    void test_lexer_quotes_and_operators() {
        auto lex = msh::Lexer::tokenize("echo 'a $b' \"c $d\" 2>&1 | grep -n foo && true # comment");
        check(lex.ok, "lexer should succeed");
        check(lex.tokens.size() == 10, "expected 10 tokens");
        check(lex.tokens[0].kind == msh::TokenKind::Word, "token 0 word");
        check(lex.tokens[1].kind == msh::TokenKind::Word && lex.tokens[1].word.has_quotes, "single quoted");
        check(lex.tokens[2].kind == msh::TokenKind::Word && lex.tokens[2].word.has_quotes, "double quoted");
        check(lex.tokens[3].kind == msh::TokenKind::RedirectDupOut && lex.tokens[3].fd_hint == 2, "2>&");
        check(lex.tokens[4].kind == msh::TokenKind::Word, "target fd 1");
        check(lex.tokens[5].kind == msh::TokenKind::Pipe, "pipe");
        check(lex.tokens[8].kind == msh::TokenKind::AndIf, "and-if");
        check(lex.tokens[9].kind == msh::TokenKind::Word, "true");
    }

    void test_lexer_errors() {
        check(!msh::Lexer::tokenize("echo 'unclosed").ok, "unclosed single quote should fail");
        check(!msh::Lexer::tokenize("echo \"unclosed").ok, "unclosed double quote should fail");
        check(!msh::Lexer::tokenize("echo trailing\\").ok, "trailing backslash should fail");
    }

    void test_parser_pipeline_and_connectors() {
        std::string input = "cat < in.txt | wc -l >> out.txt && echo ok || echo fail &";
        auto lex = msh::Lexer::tokenize(input);
        check(lex.ok, "lex ok");
        auto parsed = msh::Parser::parse(lex.tokens, input);
        check(parsed.ok, "parse ok");
        check(parsed.commands.size() == 3, "expected 3 command entries");
        check(parsed.commands[0].pipeline.commands.size() == 2, "2 stages in pipeline");
        check(parsed.commands[0].pipeline.commands[0].redirections.size() == 1, "1 input redir");
        check(parsed.commands[0].pipeline.commands[1].redirections.size() == 1, "1 append redir");
        check(parsed.commands[0].next_connector == msh::Connector::And, "&& connector");
        check(parsed.commands[1].next_connector == msh::Connector::Or, "|| connector");
        check(parsed.commands[2].pipeline.background, "background flag set");
    }

    void test_parser_errors() {
        auto bad1 = msh::Lexer::tokenize("| ls");
        check(!msh::Parser::parse(bad1.tokens, "| ls").ok, "leading pipe should fail");

        auto bad2 = msh::Lexer::tokenize("ls |");
        check(!msh::Parser::parse(bad2.tokens, "ls |").ok, "trailing pipe should fail");

        auto bad3 = msh::Lexer::tokenize("echo >");
        check(!msh::Parser::parse(bad3.tokens, "echo >").ok, "missing redir target should fail");

        auto bad4 = msh::Lexer::tokenize("true &&");
        check(!msh::Parser::parse(bad4.tokens, "true &&").ok, "trailing && should fail");
    }

    void test_expander() {
        setenv("MSH_TEST_VAR", "hello world", 1);
        setenv("MSH_TEST_HOME", "/tmp/msh_home", 1);
        setenv("HOME", "/tmp/msh_home", 1);

        auto lex = msh::Lexer::tokenize("$MSH_TEST_VAR \"$MSH_TEST_VAR\" '$MSH_TEST_VAR' $? ~ ~/sub \"\" $UNSET_XYZ");
        check(lex.ok, "lex expander ok");

        std::vector<msh::Word> words;
        for (const auto& t : lex.tokens) {
            words.push_back(t.word);
        }

        auto expanded = msh::Expander::expand_words(words, 42);
        check(expanded.size() == 8, "expected 8 expanded args");
        check(expanded[0] == "hello", "unquoted split 0");
        check(expanded[1] == "world", "unquoted split 1");
        check(expanded[2] == "hello world", "double quoted stays intact");
        check(expanded[3] == "$MSH_TEST_VAR", "single quoted stays literal");
        check(expanded[4] == "42", "$? expands last status");
        check(expanded[5] == "/tmp/msh_home", "~ expands HOME");
        check(expanded[6] == "/tmp/msh_home/sub", "~/sub expands HOME/sub");
        check(expanded[7].empty(), "empty quotes produce empty arg, unset unquoted omitted");

        unsetenv("MSH_TEST_VAR");
    }

    void test_shell_eval() {
        msh::Shell shell;
        shell.init(true);

        int rc = shell.eval_line("export MSH_X=123; false && export MSH_X=bad || export MSH_Y=ok");
        check(rc == 0, "short-circuit chain should return 0");
        const char* x = std::getenv("MSH_X");
        const char* y = std::getenv("MSH_Y");
        check(x && std::string(x) == "123", "MSH_X preserved");
        check(y && std::string(y) == "ok", "MSH_Y set via ||");

        rc = shell.eval_line("exit 7");
        check(shell.should_exit() && shell.exit_code() == 7 && rc == 7, "exit 7 sets exit state");
    }
}

int main() {
    try {
        test_lexer_quotes_and_operators();
        test_lexer_errors();
        test_parser_pipeline_and_connectors();
        test_parser_errors();
        test_expander();
        test_shell_eval();
        std::cout << "All unit tests passed.\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << ex.what() << "\n";
        return 1;
    }
}