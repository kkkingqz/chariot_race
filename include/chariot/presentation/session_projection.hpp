#pragma once

// Projection of a running RaceSession onto race-presentation/1 frames (stage
// V6, ADR-0005). Pure and output-only: it reads RaceView and RaceEvent values
// and never touches the session, so a race ends the same with or without it.

#include "chariot/presentation/presentation.hpp"
#include "chariot/race/session.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <vector>

namespace chariot::presentation {

class SessionProjection {
public:
    // [input] must be the session's validated input.
    explicit SessionProjection(const race::RaceInput& input, Scope scope = Scope::public_view);

    [[nodiscard]] const PresentationBegin& begin() const noexcept { return begin_; }

    // The snapshot of [view]. Revisions count up from 1 with each call.
    [[nodiscard]] PresentationSnapshot snapshot(const race::RaceView& view);

    // Effects for [events] (pass each event once, in order) seen with [view],
    // the view after them. Event types without a meaning for the eye are left
    // out; overtakes are derived from the order of crews between views.
    [[nodiscard]] std::vector<PresentationEffect> effects(const std::vector<race::RaceEvent>& events,
                                                          const race::RaceView& view);

    // How the showing of a session in [status] ends.
    [[nodiscard]] static PresentationEnd end(race::SessionStatus status) noexcept;

    // How long a contact or a refusal keeps its badge on the crew (race time).
    static constexpr std::int64_t badge_window_us = 1'000'000;

private:
    PresentationBegin begin_;
    double spacing_{1.5};
    std::uint64_t revision_{};
    std::uint64_t sequence_{};
    std::map<StableId, std::int64_t> lastContactUs_;
    std::map<StableId, std::int64_t> lastRefusalUs_;
    std::optional<std::vector<StableId>> lastOrder_;
};

} // namespace chariot::presentation
