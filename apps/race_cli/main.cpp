#include "chariot/presentation_jsonl/jsonl_presenter.hpp"
#include "chariot/race/validate.hpp"
#include "demo_input.hpp"
#include "paced_presenter.hpp"
#include "presentation/scripted_demo.hpp"

#include <cmath>
#include <fstream>
#include <iostream>
#include <locale>
#include <sstream>
#include <string>
#include <string_view>

#if !defined(_WIN32)
#include <csignal>
#include <sys/stat.h>
#include <unistd.h>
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

// A viewer reading stdout may go away: that stops the showing, the race
// itself played on, so the exit code stays 0. A failed write to a file is a
// real failure (a full disk must not look like success).
int presentDemo(std::ostream& out, double pace, bool readerMayLeave) {
    chariot::presentation_jsonl::JsonlPresenter jsonl(out);
    // Once the output failed there is nobody to wait for.
    race_cli::PacedPresenter paced(jsonl, pace, [&jsonl] { return jsonl.error().has_value(); });
    chariot::presentation::fixtures::playScriptedDemo(paced);
    if (const auto& error = jsonl.error()) {
        std::cerr << "present-demo: " << chariot::presentation_jsonl::toString(error->code) << ": "
                  << error->message << '\n';
        const bool readerLeft = error->code == chariot::presentation_jsonl::StreamErrorCode::writeFailed;
        return readerLeft && readerMayLeave ? 0 : 1;
    }
    return 0;
}

// Only a reader on a pipe (or socket) can "leave"; stdout redirected to a
// file or a device fails for real. Windows keeps the lenient reading.
bool stdoutIsPipe() {
#if defined(_WIN32)
    return true;
#else
    struct stat info {};
    if (fstat(STDOUT_FILENO, &info) != 0) return true;
    return S_ISFIFO(info.st_mode) || S_ISSOCK(info.st_mode);
#endif
}

bool parsePace(std::string_view text, double& pace) {
    // The classic locale reads "1.5" whatever the user's locale says.
    std::istringstream stream{std::string(text)};
    stream.imbue(std::locale::classic());
    double value = 0;
    if (!(stream >> value) || !stream.eof() || !std::isfinite(value) || value < 0) return false;
    pace = value;
    return true;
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
        if (!outPath) return presentDemo(std::cout, pace, stdoutIsPipe());
        // Binary mode keeps LF line ends on every platform.
        std::ofstream file(outPath, std::ios::binary | std::ios::trunc);
        if (!file) {
            std::cerr << "present-demo: cannot open " << outPath << '\n';
            return 1;
        }
        return presentDemo(file, pace, false);
    }
    std::cerr << "Unknown or unsupported command. This scaffold does not run races yet.\n";
    return 2;
}
