#include "chariot/race/validate.hpp"
#include "demo_input.hpp"

#include <iostream>
#include <string_view>

namespace {
void help() {
    std::cout << "race-cli 0.1.0 - P0 contract scaffold (no race simulation)\n"
              << "Usage:\n  race-cli --help\n  race-cli validate-demo\n"
              << "validate-demo checks the compiled typed fixture; no JSON parser yet.\n";
}
}

int main(int argc, char* argv[]) {
    using namespace chariot::race;
    if (argc == 1 || (argc == 2 && std::string_view(argv[1]) == "--help")) {
        help();
        return 0;
    }
    if (argc == 2 && std::string_view(argv[1]) == "validate-demo") {
        const auto input = fixtures::demoInput();
        const auto result = validateInput(input);
        for (const auto& issue : result.issues)
            std::cerr << toString(issue.code) << " at " << issue.field << ": " << issue.message << '\n';
        if (!result.ok()) return 1;
        std::cout << "P0 fixture valid: " << input.raceId << ", crews=" << input.crews.size()
                  << ", actors=" << input.characters.size() << "\n";
        return 0;
    }
    std::cerr << "Unknown or unsupported command. This scaffold does not run races yet.\n";
    return 2;
}
