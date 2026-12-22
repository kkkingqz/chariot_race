#include "chariot/race_policies/utility.hpp"

#include "chariot/race/actions.hpp"
#include "chariot/race/random.hpp"

#include <bit>
#include <cstdint>
#include <string>

namespace chariot::race::policies {
namespace {

// Without an available action (cannot happen with a catalogue whose driver
// actions include one with no requirements): keep the plan's pace.
CrewIntent fallback(const DecisionContext& context) {
    CrewIntent intent;
    intent.targetSpeedMps = context.driver.planPace * context.topSpeedMps;
    return intent;
}

CrewIntent choose(const DecisionContext& context, double tau) {
    if (!context.catalog) return fallback(context);
    auto evals = evaluateAll(*context.catalog, ActorRole::driver, context.driver);
    Pcg32 stream(context.randomKey, 0x5eedULL);
    const auto pick = softmaxChoose(evals, tau, stream.nextUnit());
    if (pick >= evals.size()) return fallback(context);
    const auto* action = findAction(*context.catalog, evals[pick].actionId, ActorRole::driver);
    auto intent = intentFromAction(*action, context);
    if (context.wantTrace) intent.alternatives = std::move(evals);
    return intent;
}

} // namespace

CrewIntent UtilityPolicy::decide(const DecisionContext& context) const {
    return choose(context, settings_.temperature > 0.0 ? settings_.temperature : 1.0);
}

std::string UtilityPolicy::policyId() const {
    // The temperature's bits, so that any change shows.
    std::string id = "utility/1 tau=";
    const auto bits = std::bit_cast<std::uint64_t>(settings_.temperature);
    static const char* hex = "0123456789abcdef";
    for (int i = 15; i >= 0; --i) id += hex[(bits >> (4 * i)) & 0xfu];
    return id;
}

CrewIntent GreedyPolicy::decide(const DecisionContext& context) const { return choose(context, 0.0); }

} // namespace chariot::race::policies
