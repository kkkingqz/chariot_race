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
    occupiedStartLane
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

// Pure P0 profile checks, not world qualification or complete race physics.
[[nodiscard]] ValidationResult validateInput(const RaceInput& input);

} // namespace chariot::race
