#pragma once

#include "chariot/race/contracts.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace chariot::race {

enum class IssueCode {
    unsupportedSchema,
    missingId,
    invalidRulesVersion,
    invalidCategory,
    invalidClock,
    invalidTrack,
    invalidSectionKind,
    invalidActorRole,
    invalidStamina,
    duplicateId,
    invalidControlMode,
    invalidCrewSize,
    unknownCharacter,
    wrongRole,
    characterReused,
    characterUnassigned,
    invalidStartLane,
    occupiedStartLane,
    invalidTurnGeometry,
    invalidStartRow,
    invalidRuleset,
    invalidPolicy,
    rulesetMismatch,
    invalidAttribute,
    invalidComponent,
    unknownComponentType,
    invalidCatalog,
    invalidCommand,
    invalidPlan,
    invalidRelationship,
    invalidInjury,
    checkpointMismatch,
    invalidBatch,
    invalidSurface   // Schema 5: roughness or obstacles (ADR-0018).
};

struct ValidationIssue {
    IssueCode code;
    std::string field;    // Human-readable C++ field path.
    std::string message;
};

struct ValidationResult {
    std::vector<ValidationIssue> issues;
    [[nodiscard]] bool ok() const noexcept { return issues.empty(); }
};

[[nodiscard]] std::string_view toString(IssueCode code) noexcept;

// Known component parameters (schema 3) with working ranges and baseline defaults.
struct ComponentParameterSpec {
    ComponentKind kind{ComponentKind::frame};
    std::string_view name;
    double min{};
    double max{};
    double fallback{};
};
[[nodiscard]] const std::vector<ComponentParameterSpec>& componentParameterCatalogue();
[[nodiscard]] const ComponentParameterSpec* findComponentParameter(ComponentKind kind, std::string_view name) noexcept;

// Pure input checks for schema 1 (P0 profile) and schema 2 (lane model),
// not world qualification or complete race physics.
[[nodiscard]] ValidationResult validateInput(const RaceInput& input);

} // namespace chariot::race
