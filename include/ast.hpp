#pragma once

#include <string>
#include <vector>


namespace msh {
    enum class QuoteMode {
        Unquoted,
        Single,
        Double,
    };

    struct WordPart {
        std::string text;
        QuoteMode quote = QuoteMode::Unquoted;
    };

    struct Word {
        std::vector<WordPart> parts;
        bool has_quotes = false;
    };

    struct Redirection {
        enum class Type {
            Input,         // <
            OutputTrunc,   // >
            OutputAppend,  // >>
            DupOutput,     // >& (e.g. 2>&1)
        };

        int fd = -1;
        Type type = Type::OutputTrunc;
        Word target;
    };

    struct SimpleCommand {
        std::vector<Word> words;
        std::vector<Redirection> redirections;
    };

    struct Pipeline {
        std::vector<SimpleCommand> commands;
        bool background = false;
        std::string display_text;
    };

    enum class Connector {
        None,
        Sequence,  // ;
        And,       // &&
        Or,        // ||
    };

    struct CommandEntry {
        Pipeline pipeline;
        Connector next_connector = Connector::None;
    };

    using CommandList = std::vector<CommandEntry>;
}