#include "chariot/presentation_jsonl/jsonl_presenter.hpp"
#include "chariot/race/validate.hpp"
#include "demo_input.hpp"
#include "paced_presenter.hpp"
#include "presentation/scripted_demo.hpp"

#include <cmath>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>

#if !defined(_WIN32)
#include <csignal>
#endif

namespace {
void help() {
    std::cout << "race-cli 0.1.0 - P0 contract scaffold (no race simulation)\n"
              << "Usage:\n  race-cli --help\n  race-cli validate-demo\n"
              << "  race-cli present-demo [--out <file.jsonl>] [--pace <speed>]\n"
              << "validate-demo checks the compiled typed fixture; no JSON parser yet.\n"
              << "present-demo writes the scripted race-presentation/1 stream (a hand-written\n"
              << "fixture, not a simulated race) to stdout or to a file.\n"
              << "--pace <speed> plays it in wall-clock time (1 = real time, 0 = at once);\n"
              << "a closed reader stops the showing, not the race.\n";
}

int presentDemo(std::ostream& out, double pace) {
    chariot::presentation_jsonl::JsonlPresenter jsonl(out);
    race_cli::PacedPresenter paced(jsonl, pace);
    chariot::presentation::fixtures::playScriptedDemo(paced);
    if (const auto& error = jsonl.error()) {
        std::cerr << "present-demo: " << chariot::presentation_jsonl::toString(error->code) << ": "
                  << error->message << '\n';
        // A viewer that went away stops the showing; the race itself played on.
        return error->code == chariot::presentation_jsonl::StreamErrorCode::writeFailed ? 0 : 1;
    }
    return 0;
}

bool parsePace(std::string_view text, double& pace) {
    try {
        std::size_t used = 0;
        pace = std::stod(std::string(text), &used);
        return used == text.size() && std::isfinite(pace) && pace >= 0;
    } catch (...) {
        return false;
    }
}
}

int main(int argc, char* argv[]) {
    using namespace chariot::race;
#if !defined(_WIN32)
    // A reader that closes the pipe must not kill the host: writes then fail
    // and the JSONL presenter stops showing (ADR-0005: output only).
    std::signal(SIGPIPE, SIG_IGN);
#endif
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
        const char* outPath = nullptr;
        double pace = 0;
        for (int i = 2; i < argc; i += 2) {
            const std::string_view option = argv[i];
            if (i + 1 >= argc || (option != "--out" && option != "--pace") ||
                (option == "--pace" && !parsePace(argv[i + 1], pace))) {
                std::cerr << "Usage: race-cli present-demo [--out <file.jsonl>] [--pace <speed>]\n";
                return 2;
            }
            if (option == "--out") outPath = argv[i + 1];
        }
        if (!outPath) return presentDemo(std::cout, pace);
        // Binary mode keeps LF line ends on every platform.
        std::ofstream file(outPath, std::ios::binary | std::ios::trunc);
        if (!file) {
            std::cerr << "present-demo: cannot open " << outPath << '\n';
            return 1;
        }
        return presentDemo(file, pace);
    }
    std::cerr << "Unknown or unsupported command. This scaffold does not run races yet.\n";
    return 2;
}
