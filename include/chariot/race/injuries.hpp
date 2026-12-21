#pragma once

// Injury catalogue (P5, ADR-0014). Content data: each injury has a severity,
// the risk (InjuryRisk formula, 0..1+) from which it becomes possible, the
// roles it applies to, and its effects for the rest of the race. Which injury
// an actor takes is the Injury check (ADR-0010); whether an injury chain ends
// in death is the FatalOutcome check with the FatalityRisk formula.
//
// The starter numbers are placeholders, tuned with the decision rules later.

#include "chariot/race/contracts.hpp"
#include "chariot/race/validate.hpp"

#include <cstdint>
#include <string_view>
#include <vector>

namespace chariot::race {

struct InjuryDefinition {
    StableId injuryId;
    std::uint32_t severity{1};          // 1 (minor) .. 5 (critical).
    double minRisk{};                   // 0..1: possible from this risk on.
    std::vector<ActorRole> roles;       // Who can take it; never empty.
    double speedFactor{1.0};            // Horse: top speed and acceleration multiplied (0.05..1).
    double handlingFactor{1.0};         // Driver or horse: crew handling multiplied (0.05..1).
    double pain{};                      // Added to the actor's pain at once (0..100).
    bool incapacitates{};               // The actor cannot go on: the crew stops (DNF injury).
};

struct InjuryCatalog {
    StableId catalogId{"starter"};
    std::uint32_t version{1};
    std::vector<InjuryDefinition> injuries;
};

// bruise, cut, sprain, fracture (incapacitates), concussion (driver, incapacitates).
[[nodiscard]] const InjuryCatalog& starterInjuries();
// The injury of this ID, or null.
[[nodiscard]] const InjuryDefinition* findInjury(const InjuryCatalog& catalog, std::string_view injuryId);
// Unique nonempty IDs, severity 1..5, minRisk 0..1, roles nonempty and known,
// factors 0.05..1, pain 0..100, finite numbers (IssueCode::invalidInjury).
[[nodiscard]] std::vector<ValidationIssue> validateInjuryCatalog(const InjuryCatalog& catalog);

} // namespace chariot::race
