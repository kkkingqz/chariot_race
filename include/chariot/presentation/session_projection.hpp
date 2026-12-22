#pragma once

// Projection of a running RaceSession onto race-presentation/1 frames (stage
// V6, ADR-0005). Pure and output-only: it reads RaceView and RaceEvent values
// and never touches the session, so a race ends the same with or without it.

#include "chariot/presentation/presentation.hpp"
#include "chariot/race/session.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace chariot::presentation {

class SessionProjection {
public:
    // [input] must be the session's validated input.
    explicit SessionProjection(const race::RaceInput& input, Scope scope = Scope::public_view);

    [[nodiscard]] const PresentationBegin& begin() const noexcept { return begin_; }

    // Effects for [events] (pass each event once, in order) seen with [view],
    // the view after them. Event types without a meaning for the eye are left
    // out; overtakes are derived from the race order between views. Call it
    // before snapshot(view): the events set the badges that snapshot shows.
    [[nodiscard]] std::vector<PresentationEffect> effects(const std::vector<race::RaceEvent>& events,
                                                          const race::RaceView& view);

    // The snapshot of [view]. Revisions count up from 1 with each call.
    [[nodiscard]] PresentationSnapshot snapshot(const race::RaceView& view);

    // How the showing of a session in [status] ends.
    [[nodiscard]] static PresentationEnd end(race::SessionStatus status) noexcept;

    // BadgeWindow: how long a contact or a refusal keeps its badge on the crew
    // (race time). A badge is shown at least once even when snapshots are
    // further apart than the window (race-cli present --every).
    static constexpr std::int64_t badge_window_us = 1'000'000;

    // ComponentDamageBadge: the crew gets the component_damage badge once its
    // frame, running gear or harness is below this condition (1 = as new).
    static constexpr double component_damage_below = 0.5;

    // PassMargin: an overtake is shown once the passer leads by this many
    // metres after trailing by as many. Crews side by side in different lanes
    // swap the lead by centimetres; without a margin each swap would show.
    static constexpr double pass_margin_m = 2.0;

private:
    PresentationBegin begin_;
    double spacing_{1.5};
    std::uint64_t revision_{};
    std::uint64_t sequence_{};
    struct Mark {
        std::int64_t atUs{};
        bool shown{};
    };
    std::map<StableId, Mark> contact_;
    std::map<StableId, Mark> refusal_;
    // Who leads each pair of racing crews, keyed (a, b) in RaceView crew order
    // (input order, stable): true when a leads. Changes only past pass_margin_m.
    std::map<std::pair<StableId, StableId>, bool> leads_;
};

} // namespace chariot::presentation
