#pragma once

// From a chosen catalogue action to a crew intent (P4, ADR-0013). The action
// types live in situation.hpp; this header joins them with the policy port.

#include "chariot/race/policy.hpp"
#include "chariot/race/situation.hpp"

#include <optional>

namespace chariot::race {

// The driver action of this ID in the catalogue, or null.
[[nodiscard]] const ActionDefinition* findAction(const ActionCatalog& catalog, std::string_view actionId,
                                                 std::optional<ActorRole> actor = std::nullopt);

// Applies a driver action's effects to the context: pace share of the crew's
// top speed, at most one lane change (inward, outward, or away from a hazard,
// nearest free lane, inward first; forced when its value > 0.5, or when an
// avoidance has less than two seconds of travel plus 10 m to a closing lane),
// and control focus. Without a pace effect the target speed stays the current
// speed. The intent carries actionId.
[[nodiscard]] CrewIntent intentFromAction(const ActionDefinition& action, const DecisionContext& context);

// Evaluates every action of the actor in catalogue order.
[[nodiscard]] std::vector<ActionEvaluation> evaluateAll(const ActionCatalog& catalog, ActorRole actor,
                                                        const DecisionSituation& situation);

} // namespace chariot::race
