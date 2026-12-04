#pragma once

#include "ast.hpp"


namespace msh {
    class Shell;

    class Executor {
        public:
            static int execute(const CommandList& list, Shell& shell);
    };
}