#include "chariot/presentation_jsonl/jsonl_presenter.hpp"

#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace chariot::presentation_jsonl {

// Overloads for frame enums live in chariot::presentation; keep them visible
// next to this namespace's own toString(StreamErrorCode).
using chariot::presentation::toString;

namespace {

using namespace chariot::presentation;

std::string idArray(const std::vector<StableId>& ids) {
    std::string out = "[";
    for (std::size_t i = 0; i < ids.size(); ++i) {
        if (i > 0) out += ',';
        out += quote(ids[i]);
    }
    out += ']';
    return out;
}

std::string issuesText(const std::vector<FrameIssue>& issues) {
    std::string out;
    for (const auto& issue : issues) {
        if (!out.empty()) out += "; ";
        out += std::string(toString(issue.code)) + " at " + issue.field + ": " + issue.message;
    }
    return out;
}

} // namespace

std::string_view toString(StreamErrorCode code) noexcept {
    switch (code) {
    case StreamErrorCode::invalidOrder: return "invalid_order";
    case StreamErrorCode::staleRevision: return "stale_revision";
    case StreamErrorCode::staleSequence: return "stale_sequence";
    case StreamErrorCode::invalidFrame: return "invalid_frame";
    case StreamErrorCode::writeFailed: return "write_failed";
    }
    return "unknown";
}

std::string quote(std::string_view text) {
    static constexpr char hex[] = "0123456789abcdef";
    std::string out = "\"";
    for (const char raw : text) {
        const auto c = static_cast<unsigned char>(raw);
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                out += "\\u00";
                out += hex[c >> 4];
                out += hex[c & 0x0F];
            } else {
                out += raw;  // UTF-8 passes through unchanged.
            }
        }
    }
    out += '"';
    return out;
}

std::string formatDecimal(double value) {
    // Callers validate finiteness first; keep the output well formed anyway.
    if (!std::isfinite(value)) return "0";
    // printf rounds the exact binary value correctly. The C locale of the host
    // process may put another decimal separator there (a comma, or a
    // multi-byte one), so the text is rebuilt from its digits; "%f" never
    // adds digit grouping.
    char buffer[400];
    std::snprintf(buffer, sizeof buffer, "%.3f", value);
    const std::string printed = buffer;
    std::string whole, fraction;
    bool negative = false, inFraction = false;
    for (const char c : printed) {
        if (c == '-' && whole.empty() && !inFraction) negative = true;
        else if (c >= '0' && c <= '9') (inFraction ? fraction : whole) += c;
        else if (!whole.empty()) inFraction = true;  // The separator, whatever it is.
    }
    while (!fraction.empty() && fraction.back() == '0') fraction.pop_back();
    if (whole.empty()) whole = "0";
    std::string text = whole;
    if (!fraction.empty()) text += '.' + fraction;
    if (negative && text != "0") text.insert(0, 1, '-');
    return text;
}

std::string toJson(const PresentationBegin& frame) {
    std::string out = "{\"kind\":\"begin\",\"protocol\":";
    out += quote(protocol_name);
    out += ",\"schemaVersion\":" + std::to_string(frame.schemaVersion);
    out += ",\"raceId\":" + quote(frame.raceId);
    out += ",\"scope\":" + quote(toString(frame.scope));
    out += ",\"tickDurationUs\":" + std::to_string(frame.tickDurationUs);
    out += ",\"track\":{\"trackId\":" + quote(frame.track.trackId);
    out += ",\"laps\":" + std::to_string(frame.track.laps) + ",\"sections\":[";
    for (std::size_t i = 0; i < frame.track.sections.size(); ++i) {
        const auto& section = frame.track.sections[i];
        if (i > 0) out += ',';
        out += "{\"sectionId\":" + quote(section.sectionId);
        out += ",\"kind\":" + quote(toString(section.kind));
        out += ",\"lengthMeters\":" + formatDecimal(section.lengthMeters);
        out += ",\"laneCount\":" + std::to_string(section.laneCount);
        // Turn geometry (ADR-0007), only where the input gives it.
        if (section.innerRadiusMeters > 0) out += ",\"innerRadiusMeters\":" + formatDecimal(section.innerRadiusMeters);
        if (section.laneSpacingMeters > 0) out += ",\"laneSpacingMeters\":" + formatDecimal(section.laneSpacingMeters);
        // Section surfaces (ADR-0018), only where the input gives them.
        if (section.roughness > 0) out += ",\"roughness\":" + formatDecimal(section.roughness);
        if (!section.obstacles.empty()) {
            out += ",\"obstacles\":[";
            for (std::size_t k = 0; k < section.obstacles.size(); ++k) {
                const auto& o = section.obstacles[k];
                if (k > 0) out += ',';
                out += "{\"obstacleId\":" + quote(o.obstacleId);
                out += ",\"atFraction\":" + formatDecimal(o.atFraction);
                out += ",\"lanes\":[";
                for (std::size_t l = 0; l < o.lanes.size(); ++l) {
                    if (l > 0) out += ',';
                    out += std::to_string(o.lanes[l]);
                }
                out += "]}";
            }
            out += ']';
        }
        out += '}';
    }
    out += ']';
    if (frame.track.laneCount > 0) out += ",\"laneCount\":" + std::to_string(frame.track.laneCount);
    out += "},\"crews\":[";
    for (std::size_t i = 0; i < frame.crews.size(); ++i) {
        const auto& crew = frame.crews[i];
        if (i > 0) out += ',';
        out += "{\"crewId\":" + quote(crew.crewId);
        out += ",\"driverId\":" + quote(crew.driverId);
        out += ",\"horseIds\":" + idArray(crew.horseIds);
        out += ",\"startLane\":" + std::to_string(crew.startLane);
        out += ",\"controlMode\":" + quote(toString(crew.controlMode)) + '}';
    }
    out += "]}";
    return out;
}

std::string toJson(const PresentationSnapshot& frame) {
    std::string out = "{\"kind\":\"snapshot\",\"revision\":" + std::to_string(frame.revision);
    out += ",\"tick\":" + std::to_string(frame.tick);
    out += ",\"status\":" + quote(toString(frame.status)) + ",\"crews\":[";
    for (std::size_t i = 0; i < frame.crews.size(); ++i) {
        const auto& crew = frame.crews[i];
        if (i > 0) out += ',';
        out += "{\"crewId\":" + quote(crew.crewId);
        out += ",\"lap\":" + std::to_string(crew.lap);
        out += ",\"sectionId\":" + quote(crew.sectionId);
        out += ",\"progressMeters\":" + formatDecimal(crew.progressMeters);
        out += ",\"lateralMeters\":" + formatDecimal(crew.lateralMeters);
        out += ",\"speedMps\":" + formatDecimal(crew.speedMps);
        out += ",\"state\":" + quote(toString(crew.state));
        if (crew.place) out += ",\"place\":" + std::to_string(*crew.place);
        out += ",\"badges\":" + idArray(crew.badges);
        if (crew.lane) out += ",\"lane\":" + std::to_string(*crew.lane);
        if (crew.targetLane) out += ",\"targetLane\":" + std::to_string(*crew.targetLane);
        if (crew.laneChange) out += ",\"laneChange\":" + formatDecimal(*crew.laneChange);
        if (!crew.debug.empty()) {
            out += ",\"debug\":{";
            for (std::size_t k = 0; k < crew.debug.size(); ++k) {
                const auto& entry = crew.debug[k];
                if (k > 0) out += ',';
                out += quote(entry.key) + ':';
                if (const auto* number = std::get_if<double>(&entry.value)) out += formatDecimal(*number);
                else if (const auto* text = std::get_if<std::string>(&entry.value)) out += quote(*text);
                else out += std::get<bool>(entry.value) ? "true" : "false";
            }
            out += '}';
        }
        out += '}';
    }
    out += "]}";
    return out;
}

std::string toJson(const PresentationEffect& frame) {
    std::string out = "{\"kind\":\"effect\",\"sequence\":" + std::to_string(frame.sequence);
    out += ",\"effectId\":" + quote(frame.effectId);
    out += ",\"tick\":" + std::to_string(frame.tick);
    out += ",\"subjects\":" + idArray(frame.subjects);
    if (frame.sectionId) out += ",\"sectionId\":" + quote(*frame.sectionId);
    out += '}';
    return out;
}

std::string toJson(const PresentationEnd& frame) {
    return "{\"kind\":\"end\",\"reason\":" + quote(toString(frame.reason)) + '}';
}

void JsonlPresenter::fail(StreamErrorCode code, std::string message) {
    if (!error_) error_ = StreamError{code, std::move(message)};
}

void JsonlPresenter::writeLine(const std::string& line) {
    out_ << line << '\n';
    out_.flush();
    if (!out_) fail(StreamErrorCode::writeFailed, "output stream failed");
}

void JsonlPresenter::begin(const PresentationBegin& frame) {
    if (error_) return;
    if (phase_ != Phase::initial) return fail(StreamErrorCode::invalidOrder, "begin must be the first and only begin frame");
    if (const auto issues = validateBegin(frame); !issues.empty())
        return fail(StreamErrorCode::invalidFrame, "begin: " + issuesText(issues));
    begin_ = frame;
    phase_ = Phase::open;
    writeLine(toJson(frame));
}

void JsonlPresenter::present(const PresentationSnapshot& frame) {
    if (error_) return;
    if (phase_ != Phase::open) return fail(StreamErrorCode::invalidOrder, "snapshot outside begin..end");
    if (lastRevision_ && frame.revision <= *lastRevision_)
        return fail(StreamErrorCode::staleRevision, "revision " + std::to_string(frame.revision) + " after " + std::to_string(*lastRevision_));
    if (lastTick_ && frame.tick < *lastTick_)
        return fail(StreamErrorCode::invalidOrder, "snapshot tick " + std::to_string(frame.tick) + " before " + std::to_string(*lastTick_));
    if (const auto issues = validateSnapshot(begin_, frame); !issues.empty())
        return fail(StreamErrorCode::invalidFrame, "snapshot: " + issuesText(issues));
    lastRevision_ = frame.revision;
    lastTick_ = frame.tick;
    writeLine(toJson(frame));
}

void JsonlPresenter::effect(const PresentationEffect& frame) {
    if (error_) return;
    if (phase_ != Phase::open) return fail(StreamErrorCode::invalidOrder, "effect outside begin..end");
    if (lastSequence_ && frame.sequence <= *lastSequence_)
        return fail(StreamErrorCode::staleSequence, "sequence " + std::to_string(frame.sequence) + " after " + std::to_string(*lastSequence_));
    if (const auto issues = validateEffect(begin_, frame); !issues.empty())
        return fail(StreamErrorCode::invalidFrame, "effect: " + issuesText(issues));
    lastSequence_ = frame.sequence;
    writeLine(toJson(frame));
}

void JsonlPresenter::end(const PresentationEnd& frame) {
    if (error_) return;
    if (phase_ != Phase::open) return fail(StreamErrorCode::invalidOrder, "end must follow begin exactly once");
    if (const auto issues = validateEnd(frame); !issues.empty())
        return fail(StreamErrorCode::invalidFrame, "end: " + issuesText(issues));
    phase_ = Phase::closed;
    writeLine(toJson(frame));
}

} // namespace chariot::presentation_jsonl
