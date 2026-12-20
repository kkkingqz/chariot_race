#include "chariot/presentation_jsonl/jsonl_presenter.hpp"
#include "chariot/race/validate.hpp"
#include "demo_input.hpp"
#include "presentation/scripted_demo.hpp"

#include <fstream>
#include <iostream>
#include <string>
#include <string_view>

namespace {
void help() {
    std::cout << "race-cli 0.1.0 - P0 contract scaffold (no race simulation)\n"
              << "Usage:\n  race-cli --help\n  race-cli validate-demo\n"
              << "  race-cli present-demo [--out <file.jsonl>]\n"
              << "validate-demo checks the compiled typed fixture; no JSON parser yet.\n"
              << "present-demo writes the scripted race-presentation/1 stream (a hand-written\n"
              << "fixture, not a simulated race) to stdout or to a file.\n";
}

int presentDemo(std::ostream& out) {
    chariot::presentation_jsonl::JsonlPresenter presenter(out);
    chariot::presentation::fixtures::playScriptedDemo(presenter);
    if (const auto& error = presenter.error()) {
        std::cerr << "present-demo: " << chariot::presentation_jsonl::toString(error->code) << ": "
                  << error->message << '\n';
        return 1;
    }
    return 0;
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
    if (argc >= 2 && std::string_view(argv[1]) == "present-demo") {
        if (argc == 2) return presentDemo(std::cout);
        if (argc == 4 && std::string_view(argv[2]) == "--out") {
            // Binary mode keeps LF line ends on every platform.
            std::ofstream file(argv[3], std::ios::binary | std::ios::trunc);
            if (!file) {
                std::cerr << "present-demo: cannot open " << argv[3] << '\n';
                return 1;
            }
            return presentDemo(file);
        }
        std::cerr << "Usage: race-cli present-demo [--out <file.jsonl>]\n";
        return 2;
    }
    std::cerr << "Unknown or unsupported command. This scaffold does not run races yet.\n";
    return 2;
}
