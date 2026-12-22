#pragma once

// Writer of the race-presentation/1 JSON Lines stream (docs/contracts/PRESENTATION.md).
// Adapter outside race_core: the core never links or includes it.

#include "chariot/presentation/presentation.hpp"

#include <cstdint>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>

namespace chariot::presentation_jsonl {

enum class StreamErrorCode : std::uint8_t {
    invalidOrder,   // begin not first, frame after end, second begin or end
    staleRevision,  // snapshot revision not greater than the previous one
    staleSequence,  // effect sequence not greater than the previous one
    invalidFrame,   // frame failed validateBegin/validateSnapshot/validateEffect
    writeFailed     // the output stream reported failure
};

struct StreamError {
    StreamErrorCode code;
    std::string message;
};

[[nodiscard]] std::string_view toString(StreamErrorCode code) noexcept;

// Writes one JSON object per line, LF terminated, flushed after every frame.
// Decimals are rounded to 0.001 (metres, metres per second) with a dot separator.
// The first error stops all further output and is kept in error(); the race
// is never told, because a presenter does not write back (ADR-0005).
class JsonlPresenter final : public presentation::IRacePresenter {
public:
    explicit JsonlPresenter(std::ostream& out) : out_(out) {}

    void begin(const presentation::PresentationBegin& frame) override;
    void present(const presentation::PresentationSnapshot& frame) override;
    void effect(const presentation::PresentationEffect& frame) override;
    void end(const presentation::PresentationEnd& frame) override;

    [[nodiscard]] const std::optional<StreamError>& error() const noexcept { return error_; }
    [[nodiscard]] bool ok() const noexcept { return !error_.has_value(); }

private:
    enum class Phase : std::uint8_t { initial, open, closed };

    void fail(StreamErrorCode code, std::string message);
    void writeLine(const std::string& line);

    std::ostream& out_;
    Phase phase_{Phase::initial};
    presentation::PresentationBegin begin_;
    std::optional<std::uint64_t> lastRevision_;
    std::optional<std::uint64_t> lastTick_;
    std::optional<std::uint64_t> lastSequence_;
    std::optional<StreamError> error_;
};

// Pure serialisers, exposed for tests. They do not validate.
[[nodiscard]] std::string toJson(const presentation::PresentationBegin& frame);
[[nodiscard]] std::string toJson(const presentation::PresentationSnapshot& frame);
[[nodiscard]] std::string toJson(const presentation::PresentationEffect& frame);
[[nodiscard]] std::string toJson(const presentation::PresentationEnd& frame);
[[nodiscard]] std::string formatDecimal(double value);
[[nodiscard]] std::string quote(std::string_view text);

} // namespace chariot::presentation_jsonl
