#pragma once

#include <optional>
#include <string>
#include <vector>


namespace msh {
    class Shell;
    
    namespace builtins {
        bool is_builtin(const std::string& name);
        int run(const std::vector<std::string>& args, Shell& shell);
        std::optional<std::string> find_in_path(const std::string& command);
    }
}