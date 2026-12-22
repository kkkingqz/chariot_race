#pragma once

// Host-side decorator for live showing (ADR-0006, stage V5): waits in wall
// clock between snapshots so a stream plays at race speed. It belongs to the
// CLI host, never to race_core: the race itself has no clock (ADR-0003).

#include "chariot/presentation/presentation.hpp"

#include <chrono>
#include <functional>
#include <utility>
#include <optional>
#include <thread>

namespace race_cli {

class PacedPresenter final : public chariot::presentation::IRacePresenter {
public:
    // [stopped] tells when waiting is pointless, for example when the output
    // already failed because the reader went away.
    PacedPresenter(chariot::presentation::IRacePresenter& inner, double speed, std::function<bool()> stopped = {})
        : inner_(inner), speed_(speed), stopped_(std::move(stopped)) {}

    void begin(const chariot::presentation::PresentationBegin& frame) override {
        tickDurationUs_ = frame.tickDurationUs;
        inner_.begin(frame);
    }

    void present(const chariot::presentation::PresentationSnapshot& frame) override {
        if (lastTick_ && !(stopped_ && stopped_())) {
            const auto delay = chariot::presentation::pacingDelayMicroseconds(*lastTick_, frame.tick, tickDurationUs_, speed_);
            if (delay > 0) std::this_thread::sleep_for(std::chrono::microseconds(delay));
        }
        lastTick_ = frame.tick;
        inner_.present(frame);
    }

    void effect(const chariot::presentation::PresentationEffect& frame) override { inner_.effect(frame); }
    void end(const chariot::presentation::PresentationEnd& frame) override { inner_.end(frame); }

private:
    chariot::presentation::IRacePresenter& inner_;
    double speed_;
    std::function<bool()> stopped_;
    std::uint32_t tickDurationUs_{};
    std::optional<std::uint64_t> lastTick_;
};

} // namespace race_cli
