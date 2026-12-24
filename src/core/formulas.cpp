#include "chariot/race/formulas.hpp"
#include "chariot/race/random.hpp"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <string>
#include <cmath>
#include <limits>

namespace chariot::race {

namespace {
// Settings ID text: every field by name, by its bits (all are doubles).
void put(std::string& out, std::string_view name, double value) {
    out += name;
    out += '=';
    out += std::to_string(std::bit_cast<std::uint64_t>(value));
    out += ';';
}
std::string hex16(std::uint64_t v) {
    static constexpr char digits[] = "0123456789abcdef";
    std::string s(16, '0');
    for (int i = 15; i >= 0; --i, v >>= 4) s[static_cast<std::size_t>(i)] = digits[v & 15];
    return s;
}
} // namespace

std::string BaselineFormulas::formulasId() const {
    std::string text;
    const auto& s = settings_;
    put(text, "sideContactTermMps", s.sideContactTermMps);
    put(text, "contactKeepRanIn", s.contactKeepRanIn);
    put(text, "contactKeepHit", s.contactKeepHit);
    put(text, "controlLossKeep", s.controlLossKeep);
    put(text, "laneChangeSetbackKeep", s.laneChangeSetbackKeep);
    put(text, "horseTopSpeedBase", s.horseTopSpeedBase);
    put(text, "horseTopSpeedSpread", s.horseTopSpeedSpread);
    put(text, "horseAccelBase", s.horseAccelBase);
    put(text, "horseAccelSpread", s.horseAccelSpread);
    put(text, "fatigueBelowShare", s.fatigueBelowShare);
    put(text, "fatigueFloor", s.fatigueFloor);
    put(text, "weakLinkWeight", s.weakLinkWeight);
    put(text, "coordinationLossPerHorse", s.coordinationLossPerHorse);
    put(text, "driverHandlingBase", s.driverHandlingBase);
    put(text, "driverHandlingSpread", s.driverHandlingSpread);
    put(text, "wornEfficiency", s.wornEfficiency);
    put(text, "referenceMassKg", s.referenceMassKg);
    put(text, "massExponent", s.massExponent);
    put(text, "horseStaminaPerSecond", s.horseStaminaPerSecond);
    put(text, "horseStaminaAccelPerMps", s.horseStaminaAccelPerMps);
    put(text, "driverStaminaPerSecond", s.driverStaminaPerSecond);
    put(text, "driverStaminaPerExtraHorse", s.driverStaminaPerExtraHorse);
    put(text, "driverStaminaSpeedShare", s.driverStaminaSpeedShare);
    put(text, "driverStaminaPerManoeuvre", s.driverStaminaPerManoeuvre);
    put(text, "driverStaminaOutOfControlPerSecond", s.driverStaminaOutOfControlPerSecond);
    put(text, "enduranceSaving", s.enduranceSaving);
    put(text, "minEnduranceFactor", s.minEnduranceFactor);
    put(text, "maxEffort", s.maxEffort);
    put(text, "wearPerSeverityMps", s.wearPerSeverityMps);
    put(text, "minDurability", s.minDurability);
    put(text, "startFear", s.startFear);
    put(text, "startFearPerWill", s.startFearPerWill);
    put(text, "startWillToWin", s.startWillToWin);
    put(text, "startWillPerPride", s.startWillPerPride);
    put(text, "startExcitement", s.startExcitement);
    put(text, "startExcitementPerTemperament", s.startExcitementPerTemperament);
    put(text, "stateRelaxPerSecond", s.stateRelaxPerSecond);
    put(text, "painRelaxPerSecond", s.painRelaxPerSecond);
    put(text, "fearPerSeverityMps", s.fearPerSeverityMps);
    put(text, "fearOutOfControlPerSecond", s.fearOutOfControlPerSecond);
    put(text, "fearHazardPerSecond", s.fearHazardPerSecond);
    put(text, "willLastLapPerSecond", s.willLastLapPerSecond);
    put(text, "willRivalPerSecond", s.willRivalPerSecond);
    put(text, "excitementRivalPerSecond", s.excitementRivalPerSecond);
    put(text, "painPerSeverityMps", s.painPerSeverityMps);
    put(text, "painFatiguePerSecond", s.painFatiguePerSecond);
    put(text, "refuseShareToStop", s.refuseShareToStop);
    put(text, "panicShareToBolt", s.panicShareToBolt);
    put(text, "injuryRiskPerSeverityMps", s.injuryRiskPerSeverityMps);
    put(text, "injuryRiskWreck", s.injuryRiskWreck);
    put(text, "injuryRiskPerSpeedMps", s.injuryRiskPerSpeedMps);
    put(text, "injuryRiskStrike", s.injuryRiskStrike);
    put(text, "injuryRiskStrikePerStrength", s.injuryRiskStrikePerStrength);
    put(text, "injuryEnduranceSaving", s.injuryEnduranceSaving);
    put(text, "fatalityPerSeverity", s.fatalityPerSeverity);
    put(text, "fatalityPerInjury", s.fatalityPerInjury);
    put(text, "fatalityWreck", s.fatalityWreck);
    put(text, "fatalityPerSpeedMps", s.fatalityPerSpeedMps);
    put(text, "fatalityPerPain", s.fatalityPerPain);
    put(text, "strikeFear", s.strikeFear);
    put(text, "strikePain", s.strikePain);
    put(text, "strikeExcitement", s.strikeExcitement);
    put(text, "exhaustionBelowShare", s.exhaustionBelowShare);
    put(text, "exhaustedTopSpeed", s.exhaustedTopSpeed);
    put(text, "exhaustedAcceleration", s.exhaustedAcceleration);
    put(text, "exhaustedHandling", s.exhaustedHandling);
    put(text, "exhaustedCoordination", s.exhaustedCoordination);
    put(text, "dodgeKeep", s.dodgeKeep);
    put(text, "dodgeKeepPerSeverityMps", s.dodgeKeepPerSeverityMps);
    put(text, "fallBehindMarginMps", s.fallBehindMarginMps);
    put(text, "dodgeMinKeep", s.dodgeMinKeep);
    put(text, "riderlessKeep", s.riderlessKeep);
    put(text, "riderlessSettleSeconds", s.riderlessSettleSeconds);
    put(text, "riderlessSeconds", s.riderlessSeconds);
    put(text, "riderlessSecondsPerFear", s.riderlessSecondsPerFear);
    put(text, "roughSlowdown", s.roughSlowdown);
    put(text, "roughShockPerRoughness", s.roughShockPerRoughness);
    put(text, "roughShockPerOverMps", s.roughShockPerOverMps);
    put(text, "obstacleApproachMps", s.obstacleApproachMps);
    put(text, "obstacleImpactShare", s.obstacleImpactShare);
    put(text, "obstacleClearKeep", s.obstacleClearKeep);
    return "baseline/1 " + hex16(stableHash(text));
}


double BaselineFormulas::contactSeverity(const ContactSeverityInput& input) const {
    const double other = input.hitIsDebris ? 0.0 : input.hitSpeedMps;
    if (!input.fromSide) return std::max(0.0, input.hitterSpeedMps - other);
    return std::abs(input.hitterSpeedMps - other) + settings_.sideContactTermMps;
}

double BaselineFormulas::contactSpeed(const ContactSpeedInput& input) const {
    return input.speedMps * (input.ranIn ? settings_.contactKeepRanIn : settings_.contactKeepHit);
}

double BaselineFormulas::controlLossSpeed(const ControlLossSpeedInput& input) const {
    return input.speedAtLossMps * settings_.controlLossKeep;
}

double BaselineFormulas::laneChangeSetbackSpeed(const LaneChangeSetbackInput& input) const {
    return input.speedMps * settings_.laneChangeSetbackKeep;
}

double componentParameter(const ComponentProfile& component, std::string_view name, double fallback) {
    const auto it = component.parameters.find(name);
    return it == component.parameters.end() ? fallback : it->second;
}

std::uint32_t skillLevel(const ActorProfile& actor, std::string_view skill) {
    const auto it = actor.skills.find(skill);
    return it == actor.skills.end() ? 3u : it->second;
}

namespace {
// Working scale 1..6 to 0..1 (GDD source normalisation).
double norm(double value) { return std::clamp((value - 1.0) / 5.0, 0.0, 1.0); }
double share(const ActorProfile& actor) {
    return actor.maxStamina > 0.0 ? std::clamp(actor.stamina / actor.maxStamina, 0.0, 1.0) : 0.0;
}
} // namespace

HorseCapability BaselineFormulas::horseCapability(const HorseCapabilityInput& input) const {
    const auto& a = input.horse->attributes;
    const double speedFactor = settings_.horseTopSpeedBase + settings_.horseTopSpeedSpread * norm(0.5 * (a.strength + a.agility));
    const double accelFactor = settings_.horseAccelBase + settings_.horseAccelSpread * norm(a.strength);
    const double s = share(*input.horse);
    double fatigue = 1.0;
    if (s < settings_.fatigueBelowShare && settings_.fatigueBelowShare > 0.0)
        fatigue = settings_.fatigueFloor + (1.0 - settings_.fatigueFloor) * s / settings_.fatigueBelowShare;
    return {input.baseTopSpeedMps * speedFactor * fatigue, input.baseAccelerationMps2 * accelFactor * fatigue};
}

CrewCapability BaselineFormulas::crewCapability(const CrewCapabilityInput& input) const {
    CrewCapability out;
    if (input.horses.empty()) return out;
    double minTop = input.horses[0].topSpeedMps, minAccel = input.horses[0].accelerationMps2;
    double sumTop = 0.0, sumAccel = 0.0;
    for (const auto& h : input.horses) {
        minTop = std::min(minTop, h.topSpeedMps);
        minAccel = std::min(minAccel, h.accelerationMps2);
        sumTop += h.topSpeedMps;
        sumAccel += h.accelerationMps2;
    }
    const double n = static_cast<double>(input.horses.size());
    const double w = std::clamp(settings_.weakLinkWeight, 0.0, 1.0);
    double top = w * minTop + (1.0 - w) * sumTop / n;
    double accel = w * minAccel + (1.0 - w) * sumAccel / n;
    static const ActorProfile noDriver{};
    static const ComponentProfile noComponent{};
    const auto& driverProfile = input.driver ? *input.driver : noDriver;
    const auto& frame = input.frame ? *input.frame : noComponent;
    const auto& gear = input.runningGear ? *input.runningGear : noComponent;
    const auto& harness = input.harness ? *input.harness : noComponent;
    const double driving = norm(skillLevel(driverProfile, "driving"));
    out.coordination = std::clamp(1.0 - settings_.coordinationLossPerHorse * (n - 1.0) * (1.0 - driving), 0.0, 1.0);
    const double worn = std::clamp(settings_.wornEfficiency, 0.0, 1.0);
    auto efficiency = [worn](const ComponentProfile& c) { return worn + (1.0 - worn) * std::clamp(c.condition, 0.0, 1.0); };
    const double transfer = componentParameter(harness, "transfer", 1.0) * efficiency(harness);
    const double drag = std::clamp(componentParameter(gear, "rollingDrag", 0.0), 0.0, 0.9);
    const double reference = std::max(1.0, settings_.referenceMassKg);
    const double mass = std::max(1.0, componentParameter(frame, "massKg", reference));
    top *= out.coordination * (1.0 - drag) * std::min(1.0, transfer) * efficiency(gear);
    accel *= out.coordination * transfer * std::pow(reference / mass, settings_.massExponent);
    out.topSpeedMps = top;
    out.accelerationMps2 = accel;
    const auto& d = driverProfile.attributes;
    const double driver = settings_.driverHandlingBase + settings_.driverHandlingSpread * norm(0.5 * (d.agility + skillLevel(driverProfile, "driving")));
    out.handling = driver * componentParameter(frame, "handling", 1.0) * efficiency(frame) *
                   componentParameter(gear, "handling", 1.0) * componentParameter(harness, "control", 1.0);
    return out;
}

double BaselineFormulas::cornerSpeed(const CornerSpeedInput& input) const {
    if (!std::isfinite(input.radiusMeters)) return std::numeric_limits<double>::infinity();
    return std::sqrt(std::max(0.0, input.lateralAccelMps2 * input.radiusMeters)) * input.handling;
}

double BaselineFormulas::staminaUse(const StaminaUseInput& input) const {
    if (input.seconds <= 0.0) return 0.0;
    if (!input.actor) return 0.0;
    const double endurance = 1.0 - settings_.enduranceSaving * (static_cast<double>(input.actor->attributes.endurance) - 3.0);
    if (input.actor->role == ActorRole::driver) {
        const double speedShare = input.crewTopSpeedMps > 0.0 && input.seconds > 0.0
                                      ? std::clamp(input.distanceMeters / input.seconds / input.crewTopSpeedMps, 0.0, settings_.maxEffort)
                                      : 0.0;
        const double extraHorses = input.horsesInCrew > 1 ? static_cast<double>(input.horsesInCrew - 1) : 0.0;
        const double reins = settings_.driverStaminaPerSecond * (1.0 + settings_.driverStaminaPerExtraHorse * extraHorses) *
                             ((1.0 - settings_.driverStaminaSpeedShare) + settings_.driverStaminaSpeedShare * speedShare);
        const double used = reins * input.seconds + settings_.driverStaminaPerManoeuvre * input.manoeuvres +
                            (input.outOfControl ? settings_.driverStaminaOutOfControlPerSecond * input.seconds : 0.0);
        return used * std::max(settings_.minEnduranceFactor, endurance);
    }
    const double speed = input.distanceMeters / input.seconds;
    const double effort = input.crewTopSpeedMps > 0.0 ? std::clamp(speed / input.crewTopSpeedMps, 0.0, settings_.maxEffort) : 0.0;
    const double gained = std::max(0.0, input.endSpeedMps - input.startSpeedMps);
    return (settings_.horseStaminaPerSecond * effort * effort * input.seconds + settings_.horseStaminaAccelPerMps * gained) *
           std::max(settings_.minEnduranceFactor, endurance);
}

double BaselineFormulas::componentWear(const ComponentWearInput& input) const {
    if (!input.component) return 1.0;
    const double durability = std::max(settings_.minDurability, componentParameter(*input.component, "durability", 1.0));
    return input.component->condition - settings_.wearPerSeverityMps * input.severityMps / durability;
}

RaceStates BaselineFormulas::raceStateStart(const RaceStateStartInput& input) const {
    RaceStates out;
    if (!input.actor) return out;
    const auto& a = input.actor->attributes;
    auto above = [](std::uint32_t v) { return static_cast<double>(v) - 3.0; };
    auto clamp100 = [](double v) { return std::clamp(v, 0.0, 100.0); };
    out.fear = clamp100(settings_.startFear + settings_.startFearPerWill * above(a.will));
    out.willToWin = clamp100(settings_.startWillToWin + settings_.startWillPerPride * (above(a.pride) + above(a.will)));
    out.excitement = clamp100(settings_.startExcitement + settings_.startExcitementPerTemperament * above(a.temperament));
    return out;
}

RaceStates BaselineFormulas::raceStateUpdate(const RaceStateUpdateInput& input) const {
    const RaceStates base = raceStateStart({input.actor});
    const double s = std::max(0.0, input.seconds);
    auto relax = [&](double current, double target, double rate) {
        return current + (target - current) * std::min(1.0, rate * s);
    };
    RaceStates out;
    out.fear = relax(input.current.fear, base.fear, settings_.stateRelaxPerSecond) +
               settings_.fearPerSeverityMps * input.contactSeverityMps +
               (input.outOfControl ? settings_.fearOutOfControlPerSecond * s : 0.0) +
               (input.hazardNear ? settings_.fearHazardPerSecond * s : 0.0);
    out.willToWin = relax(input.current.willToWin, base.willToWin, settings_.stateRelaxPerSecond) +
                    (input.lastLap ? settings_.willLastLapPerSecond * s : 0.0) +
                    settings_.willRivalPerSecond * std::clamp(input.rivalCloseness, 0.0, 1.0) * s;
    out.excitement = relax(input.current.excitement, base.excitement, settings_.stateRelaxPerSecond) +
                     settings_.excitementRivalPerSecond * std::clamp(input.rivalCloseness, 0.0, 1.0) * s;
    const double tired = std::max(0.0, 0.5 - input.staminaShare) / 0.5;
    out.pain = relax(input.current.pain, 0.0, settings_.painRelaxPerSecond) +
               settings_.painPerSeverityMps * input.contactSeverityMps + settings_.painFatiguePerSecond * tired * s;
    for (double* v : {&out.fear, &out.willToWin, &out.excitement, &out.pain})
        *v = std::isfinite(*v) ? std::clamp(*v, 0.0, 100.0) : 0.0;
    return out;
}

CrewDynamics BaselineFormulas::crewDynamics(const CrewDynamicsInput& input) const {
    CrewDynamics out;
    out.targetSpeedMps = input.driverTargetSpeedMps;
    if (input.horses.empty()) return out;
    double pace = 0.0;
    std::size_t refuse = 0, panic = 0;
    for (const auto& h : input.horses) {
        pace += h.pace;
        refuse += h.refuseRisky ? 1 : 0;
        panic += h.panic ? 1 : 0;
    }
    const double n = static_cast<double>(input.horses.size());
    out.targetSpeedMps *= pace / n;
    out.laneChangeRefused = input.riskyChange && refuse / n >= settings_.refuseShareToStop;
    out.panic = panic / n >= settings_.panicShareToBolt;
    if (out.panic) out.targetSpeedMps = input.crewTopSpeedMps;
    return out;
}

double BaselineFormulas::injuryRisk(const InjuryRiskInput& input) const {
    double risk = 0.0;
    switch (input.cause) {
        case InjuryCause::contact: risk = settings_.injuryRiskPerSeverityMps * std::max(0.0, input.severityMps); break;
        case InjuryCause::wreck:
            risk = settings_.injuryRiskWreck + settings_.injuryRiskPerSeverityMps * std::max(0.0, input.severityMps) +
                   settings_.injuryRiskPerSpeedMps * std::max(0.0, input.speedMps);
            break;
        case InjuryCause::strike:
            risk = settings_.injuryRiskStrike + settings_.injuryRiskStrikePerStrength * (input.attackerStrength - 3.0);
            break;
    }
    if (input.actor)
        risk *= std::max(0.1, 1.0 - settings_.injuryEnduranceSaving * (static_cast<double>(input.actor->attributes.endurance) - 3.0));
    return std::max(0.0, risk);
}

double BaselineFormulas::fatalityRisk(const FatalityRiskInput& input) const {
    return settings_.fatalityPerSeverity * input.worstSeverity + settings_.fatalityPerInjury * input.injuries +
           (input.wreck ? settings_.fatalityWreck : 0.0) + settings_.fatalityPerSpeedMps * std::max(0.0, input.speedMps) +
           settings_.fatalityPerPain * std::max(0.0, input.pain);
}

RaceStates BaselineFormulas::strikeImpact(const StrikeImpactInput& input) const {
    const double scale = std::max(0.0, input.attackerStrength / 3.0);
    RaceStates out = input.current;
    out.fear += settings_.strikeFear * scale;
    out.pain += settings_.strikePain * scale;
    out.excitement += settings_.strikeExcitement * scale;
    for (double* v : {&out.fear, &out.willToWin, &out.excitement, &out.pain}) *v = std::clamp(*v, 0.0, 100.0);
    return out;
}

ExhaustionPenalty BaselineFormulas::exhaustionPenalty(const ExhaustionPenaltyInput& input) const {
    ExhaustionPenalty out;
    const double threshold = std::max(1e-9, settings_.exhaustionBelowShare);
    if (!(input.driverStaminaShare < threshold)) return out;
    const double depth = 1.0 - std::clamp(input.driverStaminaShare / threshold, 0.0, 1.0);  // 0 at threshold, 1 at zero.
    auto toward = [&](double exhausted) { return 1.0 - (1.0 - exhausted) * depth; };
    out.topSpeedFactor = toward(settings_.exhaustedTopSpeed);
    out.accelerationFactor = toward(settings_.exhaustedAcceleration);
    out.handlingFactor = toward(settings_.exhaustedHandling);
    out.coordinationFactor = toward(settings_.exhaustedCoordination);
    return out;
}

double BaselineFormulas::dodgeSpeed(const DodgeSpeedInput& input) const {
    const double keep = std::clamp(settings_.dodgeKeep - settings_.dodgeKeepPerSeverityMps * input.avoidedSeverityMps / std::max(0.1, input.handling),
                                   settings_.dodgeMinKeep, 1.0);
    return input.speedMps * keep;
}

double BaselineFormulas::fallBehindSpeed(const FallBehindSpeedInput& input) const {
    return std::clamp(input.otherSpeedMps - settings_.fallBehindMarginMps, 0.0, std::max(0.0, input.speedMps));
}

RiderlessRun BaselineFormulas::riderlessRun(const RiderlessRunInput& in) const {
    const auto& s = settings_;
    const double settle = s.riderlessSettleSeconds > 0.0 ? std::clamp(in.elapsedSeconds / s.riderlessSettleSeconds, 0.0, 1.0) : 1.0;
    const double pace = s.riderlessKeep * in.crewTopSpeedMps;  // Where the horses settle without a driver.
    RiderlessRun out;
    out.targetSpeedMps = std::max(0.0, std::min(in.speedAtLossMps + (pace - in.speedAtLossMps) * settle, in.crewTopSpeedMps));
    out.leaveTrack = in.elapsedSeconds >= s.riderlessSeconds + s.riderlessSecondsPerFear * std::clamp(in.horseFear, 0.0, 100.0);
    return out;
}

double BaselineFormulas::roughSpeed(const RoughSpeedInput& in) const {
    if (!(in.roughness > 0.0)) return std::numeric_limits<double>::infinity();
    const double share = std::max(0.0, 1.0 - settings_.roughSlowdown * std::clamp(in.roughness, 0.0, 1.0));
    return std::max(0.0, in.baseSpeedMps * share * in.handling);
}

double BaselineFormulas::roughShock(const RoughShockInput& in) const {
    const double over = std::isfinite(in.speedLimitMps) ? std::max(0.0, in.speedMps - in.speedLimitMps) : 0.0;
    const double raw = std::clamp(in.roughness, 0.0, 1.0) * settings_.roughShockPerRoughness + over * settings_.roughShockPerOverMps;
    return raw / std::max(0.1, in.handling);
}

double BaselineFormulas::obstacleApproachSpeed(const ObstacleApproachSpeedInput& in) const {
    return std::max(0.0, settings_.obstacleApproachMps * in.handling);
}

double BaselineFormulas::obstacleImpact(const ObstacleImpactInput& in) const {
    return std::max(0.0, in.speedMps * settings_.obstacleImpactShare);
}

double BaselineFormulas::obstacleClearSpeed(const ObstacleClearSpeedInput& in) const {
    return std::max(0.0, in.speedMps * settings_.obstacleClearKeep);
}

} // namespace chariot::race
