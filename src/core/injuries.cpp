#include "chariot/race/injuries.hpp"

#include <cmath>
#include <set>
#include <string>

namespace chariot::race {

const InjuryCatalog& starterInjuries() {
    using R = ActorRole;
    static const InjuryCatalog catalog{"starter", 1, {
        {"bruise", 1, 0.15, {R::driver, R::horse}, 0.99, 0.99, 10.0, false},
        {"cut", 2, 0.3, {R::driver, R::horse}, 0.97, 0.97, 20.0, false},
        {"sprain", 3, 0.5, {R::driver, R::horse}, 0.85, 0.9, 35.0, false},
        {"fracture", 4, 0.75, {R::driver, R::horse}, 0.3, 0.5, 60.0, true},
        {"concussion", 5, 0.9, {R::driver}, 1.0, 0.3, 50.0, true},
    }};
    return catalog;
}

const InjuryDefinition* findInjury(const InjuryCatalog& catalog, std::string_view injuryId) {
    for (const auto& i : catalog.injuries)
        if (i.injuryId == injuryId) return &i;
    return nullptr;
}

std::vector<ValidationIssue> validateInjuryCatalog(const InjuryCatalog& catalog) {
    std::vector<ValidationIssue> issues;
    auto add = [&](std::string field, std::string message) {
        issues.push_back({IssueCode::invalidInjury, std::move(field), std::move(message)});
    };
    if (catalog.catalogId.empty()) add("catalogId", "catalogue ID must be nonempty");
    if (catalog.version == 0) add("version", "must be positive");
    std::set<StableId> ids;
    for (std::size_t i = 0; i < catalog.injuries.size(); ++i) {
        const auto& d = catalog.injuries[i];
        const auto field = "injuries[" + std::to_string(i) + "]";
        if (d.injuryId.empty()) add(field + ".injuryId", "injury ID must be nonempty");
        else if (!ids.insert(d.injuryId).second) add(field + ".injuryId", "injury ID is already used");
        if (d.severity < 1 || d.severity > 5) add(field + ".severity", "must be 1..5");
        if (!std::isfinite(d.minRisk) || d.minRisk < 0.0 || d.minRisk > 1.0) add(field + ".minRisk", "must be 0..1");
        if (d.roles.empty()) add(field + ".roles", "at least one role");
        std::set<ActorRole> seen;
        for (const auto r : d.roles) {
            if (r != ActorRole::driver && r != ActorRole::horse) add(field + ".roles", "unknown role");
            else if (!seen.insert(r).second) add(field + ".roles", "role listed twice");
        }
        for (const auto& [v, name] : {std::pair{d.speedFactor, ".speedFactor"}, {d.handlingFactor, ".handlingFactor"}})
            if (!std::isfinite(v) || v < 0.05 || v > 1.0) add(field + name, "must be 0.05..1");
        if (!std::isfinite(d.pain) || d.pain < 0.0 || d.pain > 100.0) add(field + ".pain", "must be 0..100");
    }
    return issues;
}

} // namespace chariot::race
