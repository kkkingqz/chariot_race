#pragma once

// Replaceable presentation boundary (ADR-0005, docs/contracts/PRESENTATION.md).
// Derived, output-only data: a presenter never writes back into the race.

#include "chariot/race/contracts.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace chariot::presentation {

using race::StableId;

inline constexpr std::string_view protocol_name = "race-presentation";
inline constexpr std::uint32_t protocol_schema_version = 1;
// Largest integer a JSON reader can hold exactly (2^53 - 1).
inline constexpr std::uint64_t max_exact_integer = 9'007'199'254'740'991ULL;

// public: no hidden values; debug: hidden values for every crew; player
// (G4, ADR-0021): hidden values only for crews the player drives
// (controlMode player_driver), so a game window shows the player's own
// chariot without the rivals' hidden values.
enum class Scope : std::uint8_t { public_view, debug, player };
enum class SessionStatus : std::uint8_t { ready, running, waiting_for_input, completed, faulted, aborted };
enum class CrewState : std::uint8_t { racing, finished, dnf, withdrawn, incapacitated };
enum class EndReason : std::uint8_t { completed, faulted, aborted, stopped };

struct CrewBegin {
    StableId crewId;
    StableId driverId;
    std::vector<StableId> horseIds;
    std::uint32_t startLane{};
    race::ControlMode controlMode{race::ControlMode::automatic};
};

// Immutable for the whole race.
struct PresentationBegin {
    std::uint32_t schemaVersion{protocol_schema_version};
    StableId raceId;
    Scope scope{Scope::public_view};
    std::uint32_t tickDurationUs{};
    race::TrackDefinition track;
    std::vector<CrewBegin> crews;  // Ordered by crewId.
};

// One hidden value (scope debug; scope player for player crews only).
struct DebugValue {
    std::string key;
    std::variant<double, std::string, bool> value;
};

struct CrewPresentation {
    StableId crewId;
    std::uint32_t lap{1};             // 1-based, at most track.laps.
    StableId sectionId;
    double progressMeters{};          // Along lane 0 since the start line, laps included; negative on the start grid behind it.
    double lateralMeters{};           // Signed, outward positive: lane x lane spacing (drawing only).
    double speedMps{};
    CrewState state{CrewState::racing};
    std::optional<std::uint32_t> place;  // Only when official.
    std::vector<StableId> badges;        // Semantic marks, e.g. "injury".
    // Lane model (ADR-0007), optional: the lane it is in (the one it left while
    // changing), the lane it changes to and how far the change has got (0..1).
    std::optional<std::uint32_t> lane;
    std::optional<std::uint32_t> targetLane;
    std::optional<double> laneChange;
    std::vector<DebugValue> debug;       // Scope debug, or player for a player crew; keys unique.
};

// Durable: enough to redraw the whole frame.
struct PresentationSnapshot {
    std::uint64_t revision{};  // Strictly increasing.
    std::uint64_t tick{};
    SessionStatus status{SessionStatus::running};
    std::vector<CrewPresentation> crews;  // Every crew of begin, ordered by crewId.
};

// One-shot: may be lost without harm.
struct PresentationEffect {
    std::uint64_t sequence{};  // Strictly increasing.
    StableId effectId;
    std::uint64_t tick{};
    std::vector<StableId> subjects;  // Crew IDs.
    std::optional<StableId> sectionId;
};

struct PresentationEnd {
    EndReason reason{EndReason::completed};
};

// Sink only. Call order: begin, any present/effect, end.
class IRacePresenter {
public:
    virtual ~IRacePresenter() = default;
    virtual void begin(const PresentationBegin& frame) = 0;
    virtual void present(const PresentationSnapshot& frame) = 0;
    virtual void effect(const PresentationEffect& frame) = 0;
    virtual void end(const PresentationEnd& frame) = 0;
};

// Shows nothing. A race must end the same with it as with any other presenter.
class NullPresenter final : public IRacePresenter {
public:
    void begin(const PresentationBegin&) override {}
    void present(const PresentationSnapshot&) override {}
    void effect(const PresentationEffect&) override {}
    void end(const PresentationEnd&) override {}
};

enum class FrameIssueCode {
    unsupportedSchema,
    missingId,
    invalidTrack,
    invalidClock,
    invalidNumber,
    integerTooLarge,
    duplicateId,
    unorderedCrews,
    crewMismatch,
    unknownSection,
    unknownCrew,
    invalidEnum
};

struct FrameIssue {
    FrameIssueCode code;
    std::string field;
    std::string message;
};

[[nodiscard]] std::string_view toString(FrameIssueCode code) noexcept;
[[nodiscard]] std::string_view toString(Scope value) noexcept;
[[nodiscard]] std::string_view toString(SessionStatus value) noexcept;
[[nodiscard]] std::string_view toString(CrewState value) noexcept;
[[nodiscard]] std::string_view toString(EndReason value) noexcept;
[[nodiscard]] std::string_view toString(race::SectionKind value) noexcept;
[[nodiscard]] std::string_view toString(race::ControlMode value) noexcept;

// Wall-clock pause a live host may take before showing a snapshot at [tick]
// after one at [previousTick], so that the race plays at [speed] times real
// time. Pure arithmetic: the host owns the clock, the race never sees it.
// Returns 0 for speed <= 0 (as fast as possible) or a tick not after the last.
[[nodiscard]] std::uint64_t pacingDelayMicroseconds(std::uint64_t previousTick, std::uint64_t tick,
                                                    std::uint32_t tickDurationUs, double speed) noexcept;

// Projection of a valid RaceInput: track and crews, crews ordered by crewId.
// Whether a snapshot may carry hidden values for this crew: every crew in
// debug scope, player crews (controlMode player_driver) in player scope.
[[nodiscard]] bool hiddenValuesShown(const PresentationBegin& begin, const StableId& crewId) noexcept;

[[nodiscard]] PresentationBegin makeBegin(const race::RaceInput& input, Scope scope = Scope::public_view);

// Shape checks of single frames against the begin frame. Ordering of revisions
// and sequences across frames is the stream's job (see the JSONL presenter).
[[nodiscard]] std::vector<FrameIssue> validateBegin(const PresentationBegin& frame);
[[nodiscard]] std::vector<FrameIssue> validateSnapshot(const PresentationBegin& begin, const PresentationSnapshot& frame);
[[nodiscard]] std::vector<FrameIssue> validateEffect(const PresentationBegin& begin, const PresentationEffect& frame);
[[nodiscard]] std::vector<FrameIssue> validateEnd(const PresentationEnd& frame);

// Drawing spacing of the lanes: the spacing of the first turn that gives one,
// otherwise the protocol's nominal 1.5 m. Only for lateralMeters; the race
// itself never uses lane width (ADR-0007).
[[nodiscard]] double lateralSpacing(const race::TrackDefinition& track) noexcept;

} // namespace chariot::presentation
