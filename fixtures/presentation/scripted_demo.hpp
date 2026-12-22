#pragma once

// SCRIPTED PRESENTATION FIXTURE, NOT A RACE SIMULATION.
// Crew speeds and lateral moves are written by hand below. There are no race
// rules, decisions, Stamina, contacts or physics here (AGENTS.md, ADR-0004).
// Purpose: feed presenters and the viewer with a fixed, reproducible stream
// until RaceSession (P1) can produce real snapshots.

#include "chariot/presentation/presentation.hpp"
#include "demo_input.hpp"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace chariot::presentation::fixtures {

struct ScriptedCrew {
    double progress{};
    double lateral{};
    double speed{};
    CrewState state{CrewState::racing};
    std::optional<std::uint32_t> place;
};

struct TrackPoint {
    std::uint32_t lap{1};
    StableId sectionId;
};

inline TrackPoint locate(const race::TrackDefinition& track, double progress) {
    double lapLength = 0;
    for (const auto& section : track.sections) lapLength += section.lengthMeters;
    const double total = lapLength * track.laps;
    if (progress >= total) return {track.laps, track.sections.back().sectionId};
    auto lapIndex = static_cast<std::uint32_t>(progress / lapLength);
    double offset = progress - lapIndex * lapLength;
    for (const auto& section : track.sections) {
        if (offset < section.lengthMeters) return {lapIndex + 1, section.sectionId};
        offset -= section.lengthMeters;
    }
    return {lapIndex + 1, track.sections.back().sectionId};
}

// Two two-horse crews on the demo track: crew.2 starts slower, speeds up at
// 15 s, overtakes crew.1 from the outside lane and then moves inward.
inline void playScriptedDemo(IRacePresenter& presenter) {
    const auto input = race::fixtures::demoInput(race::Category::two);
    const auto begin = makeBegin(input);
    const double dt = input.tickDurationUs / 1'000'000.0;
    double lapLength = 0;
    for (const auto& section : input.track.sections) lapLength += section.lengthMeters;
    const double total = lapLength * input.track.laps;
    constexpr double laneWidth = 1.5;  // Script value for lateral offsets only.
    constexpr std::uint64_t publishEvery = 5;

    std::vector<ScriptedCrew> crews(begin.crews.size());
    for (std::size_t i = 0; i < crews.size(); ++i)
        crews[i].lateral = begin.crews[i].startLane * laneWidth;  // Lane centre lines (ADR-0007).
    crews[0].speed = 12.0;
    crews[1].speed = 11.0;

    std::uint64_t sequence = 0;
    std::uint32_t nextPlace = 1;
    bool passed = false;
    std::vector<StableId> allCrews;
    for (const auto& crew : begin.crews) allCrews.push_back(crew.crewId);

    auto snapshot = [&](std::uint64_t tick, SessionStatus status) {
        PresentationSnapshot frame{tick, tick, status, {}};
        for (std::size_t i = 0; i < crews.size(); ++i) {
            const auto point = locate(input.track, crews[i].progress);
            frame.crews.push_back({begin.crews[i].crewId, point.lap, point.sectionId, crews[i].progress,
                                   crews[i].lateral, crews[i].speed, crews[i].state, crews[i].place, {},
                                   std::nullopt, std::nullopt, std::nullopt, {}});
        }
        presenter.present(frame);
    };
    auto effect = [&](std::uint64_t tick, const char* id, std::vector<StableId> subjects,
                      std::optional<StableId> section) {
        presenter.effect({++sequence, id, tick, std::move(subjects), std::move(section)});
    };

    presenter.begin(begin);
    snapshot(0, SessionStatus::ready);
    effect(0, "started", allCrews, std::nullopt);

    for (std::uint64_t tick = 1;; ++tick) {
        bool event = false;
        if (tick == 150) crews[1].speed = 13.0;
        for (std::size_t i = 0; i < crews.size(); ++i) {
            auto& crew = crews[i];
            if (crew.state != CrewState::racing) continue;
            crew.progress += crew.speed * dt;
            if (crew.progress >= total) {
                crew.progress = total;
                crew.speed = 0;
                crew.state = CrewState::finished;
                crew.place = nextPlace++;
                effect(tick, "finish_crossed", {begin.crews[i].crewId}, input.track.sections.back().sectionId);
                event = true;
            }
        }
        if (!passed && crews[1].progress > crews[0].progress) {
            passed = true;
            effect(tick, "pass_completed", {begin.crews[1].crewId, begin.crews[0].crewId},
                   locate(input.track, crews[1].progress).sectionId);
            event = true;
        }
        if (passed && crews[1].state == CrewState::racing && crews[1].progress - crews[0].progress >= 8.0)
            crews[1].lateral = std::max(0.0, crews[1].lateral - 0.025);

        const bool done = crews[0].state != CrewState::racing && crews[1].state != CrewState::racing;
        if (done) {
            snapshot(tick, SessionStatus::completed);
            effect(tick, "completed", allCrews, std::nullopt);
            break;
        }
        if (event || tick % publishEvery == 0) snapshot(tick, SessionStatus::running);
    }
    presenter.end({EndReason::completed});
}

} // namespace chariot::presentation::fixtures
