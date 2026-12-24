#include "chariot/race_json/race_json.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <set>
#include <string>
#include <utility>

namespace chariot::race::json {
namespace {

using nlohmann::json;
using nlohmann::ordered_json;

class Reader {
public:
    std::vector<ParseIssue> issues;

    void fail(const std::string& path, std::string message) { issues.push_back({path, std::move(message)}); }

    bool object(const json& node, const std::string& path, std::initializer_list<const char*> allowed) {
        if (!node.is_object()) {
            fail(path.empty() ? "/" : path, "expected an object");
            return false;
        }
        std::set<std::string> names(allowed.begin(), allowed.end());
        for (const auto& item : node.items())
            if (names.count(item.key()) == 0) fail(path + "/" + item.key(), "unknown field");
        return true;
    }
    const json* field(const json& node, const std::string& path, const char* name, bool required) {
        const auto it = node.find(name);
        if (it == node.end()) {
            if (required) fail(path + "/" + name, "required field is missing");
            return nullptr;
        }
        return &*it;
    }
    void string(const json& node, const std::string& path, const char* name, std::string& out, bool required = true) {
        if (const auto* v = field(node, path, name, required)) {
            if (v->is_string()) out = v->get<std::string>();
            else fail(path + "/" + name, "expected a string");
        }
    }
    template<class Unsigned>
    void unsignedInt(const json& node, const std::string& path, const char* name, Unsigned& out, bool required = true) {
        if (const auto* v = field(node, path, name, required)) {
            if (v->is_number_unsigned() && v->get<std::uint64_t>() <= std::numeric_limits<Unsigned>::max())
                out = static_cast<Unsigned>(v->get<std::uint64_t>());
            else if (v->is_number_integer() && v->get<std::int64_t>() >= 0 &&
                     static_cast<std::uint64_t>(v->get<std::int64_t>()) <= std::numeric_limits<Unsigned>::max())
                out = static_cast<Unsigned>(v->get<std::int64_t>());
            else fail(path + "/" + name, "expected a nonnegative integer in range");
        }
    }
    void signedInt(const json& node, const std::string& path, const char* name, std::int32_t& out, bool required = true) {
        if (const auto* v = field(node, path, name, required)) {
            if (v->is_number_integer() && v->get<std::int64_t>() >= std::numeric_limits<std::int32_t>::min() &&
                v->get<std::int64_t>() <= std::numeric_limits<std::int32_t>::max())
                out = static_cast<std::int32_t>(v->get<std::int64_t>());
            else fail(path + "/" + name, "expected an integer in range");
        }
    }
    void boolean(const json& node, const std::string& path, const char* name, bool& out, bool required = true) {
        if (const auto* v = field(node, path, name, required)) {
            if (v->is_boolean()) out = v->get<bool>();
            else fail(path + "/" + name, "expected true or false");
        }
    }
    void number(const json& node, const std::string& path, const char* name, double& out, bool required = true) {
        if (const auto* v = field(node, path, name, required)) {
            if (v->is_number()) out = v->get<double>();
            else fail(path + "/" + name, "expected a number");
        }
    }
};

template<class Enum>
bool enumFrom(const std::string& text, std::initializer_list<std::pair<const char*, Enum>> table, Enum& out) {
    for (const auto& [name, value] : table)
        if (text == name) { out = value; return true; }
    return false;
}

const std::initializer_list<std::pair<const char*, SectionKind>> sectionKinds = {
    {"straight", SectionKind::straight}, {"turn", SectionKind::turn}, {"rough", SectionKind::rough},
    {"obstacle", SectionKind::obstacle}, {"narrow", SectionKind::narrow}};
const std::initializer_list<std::pair<const char*, ComponentKind>> componentKinds = {
    {"frame", ComponentKind::frame}, {"running_gear", ComponentKind::running_gear}, {"harness", ComponentKind::harness}};
const std::initializer_list<std::pair<const char*, WorldviewOthers>> worldviewOthers = {
    {"kind", WorldviewOthers::kind}, {"selfish", WorldviewOthers::selfish}, {"evil", WorldviewOthers::evil}};
const std::initializer_list<std::pair<const char*, WorldviewRules>> worldviewRules = {
    {"principled", WorldviewRules::principled}, {"conformist", WorldviewRules::conformist},
    {"chaotic", WorldviewRules::chaotic}};
const std::initializer_list<std::pair<const char*, WorldviewEmotions>> worldviewEmotions = {
    {"passionate", WorldviewEmotions::passionate}, {"balanced", WorldviewEmotions::balanced},
    {"quiet", WorldviewEmotions::quiet}};
const std::initializer_list<std::pair<const char*, ActorRole>> roles = {
    {"driver", ActorRole::driver}, {"horse", ActorRole::horse}};
const std::initializer_list<std::pair<const char*, ControlMode>> controlModes = {
    {"automatic", ControlMode::automatic}, {"player_driver", ControlMode::player_driver},
    {"owner_observed", ControlMode::owner_observed}};

template<class Enum>
const char* nameOf(std::initializer_list<std::pair<const char*, Enum>> table, Enum value) {
    for (const auto& [name, v] : table)
        if (v == value) return name;
    return "unknown";
}


// ---- JSON5 (owner, 2026-12-22) ----------------------------------------------
// Input files may be JSON5: comments, trailing commas, unquoted keys,
// single-quoted strings, escapes such as \x41 and line continuations, hex
// numbers, a leading or trailing decimal point and a plus sign. The text is
// rewritten to strict JSON before parsing, so every other rule (strict fields,
// duplicate keys, ranges) stays the same. Infinity and NaN are refused: no
// field of these files may be non-finite. Errors that the JSON parser reports
// after the rewrite count the rewritten text: lines match the input except
// after a line continuation inside a string, and columns may shift.
class Json5 {
public:
    explicit Json5(std::string_view text) : in_(text) {}

    std::optional<std::string> convert(std::string& error) {
        while (i_ < in_.size()) {
            const char c = in_[i_];
            if (c == '/' && i_ + 1 < in_.size() && (in_[i_ + 1] == '/' || in_[i_ + 1] == '*')) {
                if (!comment(error)) return std::nullopt;
            } else if (c == '"' || c == '\'') {
                if (!string(error)) return std::nullopt;
            } else if (c == ',') {
                // A trailing comma before } or ] is dropped, but only after a
                // value: [,] and {,} stay invalid.
                std::size_t j = i_ + 1;
                if (!skipBlank(j, error)) return std::nullopt;
                const bool closes = j < in_.size() && (in_[j] == '}' || in_[j] == ']');
                if (!closes || !afterValue()) out_ += ',';
                ++i_;
            } else if (c == '+' || c == '-' || c == '.' || (c >= '0' && c <= '9')) {
                if (!number(error)) return std::nullopt;
            } else if (isIdentifierStart(c)) {
                if (!identifier(error)) return std::nullopt;
            } else if (const auto n = unicodeSpace(i_)) {
                out_ += ' ';
                i_ += n;
            } else {
                out_ += c;
                ++i_;
            }
        }
        return std::move(out_);
    }

private:
    static bool isIdentifierStart(char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '$';
    }
    static bool isIdentifierPart(char c) { return isIdentifierStart(c) || (c >= '0' && c <= '9'); }
    static bool isDigit(char c) { return c >= '0' && c <= '9'; }

    // Bytes of a JSON5 whitespace character that JSON does not know, or 0:
    // vertical tab, form feed, NBSP, BOM, line and paragraph separators and
    // the other Unicode space separators (Zs).
    std::size_t unicodeSpace(std::size_t at) const {
        auto starts = [&](std::string_view s) { return in_.substr(at, s.size()) == s; };
        if (in_[at] == '\v' || in_[at] == '\f') return 1;
        if (starts("\xC2\xA0")) return 2;
        if (starts("\xEF\xBB\xBF") || starts("\xE2\x80\xA8") || starts("\xE2\x80\xA9") ||
            starts("\xE1\x9A\x80") || starts("\xE2\x80\xAF") || starts("\xE2\x81\x9F") ||
            starts("\xE3\x80\x80"))
            return 3;
        if (at + 2 < in_.size() && starts("\xE2\x80") && static_cast<unsigned char>(in_[at + 2]) >= 0x80 &&
            static_cast<unsigned char>(in_[at + 2]) <= 0x8A)
            return 3;  // U+2000..U+200A
        return 0;
    }
    // True when the last character written (blanks aside) ends a value.
    bool afterValue() const {
        for (auto it = out_.rbegin(); it != out_.rend(); ++it) {
            const char c = *it;
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') continue;
            return c != '[' && c != '{' && c != ',' && c != ':';
        }
        return false;
    }
    // A number must not run into the next token: "2+3", "1e0+3" and "0x4.5"
    // would otherwise reach the JSON parser as one number.
    bool numberEnds(std::string& error) const {
        if (i_ >= in_.size()) return true;
        const char c = in_[i_];
        if (isIdentifierPart(c) || c == '.' || c == '+' || c == '-')
            return fail(error, std::string("unexpected '") + c + "' after a number");
        return true;
    }
    static void escapeControl(std::string& out, char c) {
        static const char* hex = "0123456789abcdef";
        out += "\\u00";
        out += hex[(c >> 4) & 0xf];
        out += hex[c & 0xf];
    }
    std::size_t lineAt(std::size_t at) const {
        return 1 + static_cast<std::size_t>(std::count(in_.begin(), in_.begin() + static_cast<std::ptrdiff_t>(at), '\n'));
    }
    bool fail(std::string& error, std::string message) const {
        error = "JSON5 line " + std::to_string(lineAt(i_)) + ": " + std::move(message);
        return false;
    }
    // Skips whitespace and comments from j without writing; false on an unclosed comment.
    bool skipBlank(std::size_t& j, std::string& error) const {
        while (j < in_.size()) {
            const char c = in_[j];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') ++j;
            else if (const auto n = unicodeSpace(j)) j += n;
            else if (c == '/' && j + 1 < in_.size() && in_[j + 1] == '/') {
                while (j < in_.size() && in_[j] != '\n') ++j;
            } else if (c == '/' && j + 1 < in_.size() && in_[j + 1] == '*') {
                const auto end = in_.find("*/", j + 2);
                if (end == std::string_view::npos) {
                    error = "JSON5 line " + std::to_string(lineAt(j)) + ": unclosed comment";
                    return false;
                }
                j = end + 2;
            } else break;
        }
        return true;
    }
    // A comment becomes spaces (its newlines kept, so line numbers stay).
    bool comment(std::string& error) {
        std::size_t j = i_;
        if (in_[i_ + 1] == '/') {
            while (j < in_.size() && in_[j] != '\n') ++j;
        } else {
            const auto end = in_.find("*/", i_ + 2);
            if (end == std::string_view::npos) return fail(error, "unclosed comment");
            j = end + 2;
        }
        for (; i_ < j; ++i_) out_ += in_[i_] == '\n' ? '\n' : ' ';
        return true;
    }
    bool string(std::string& error) {
        const char quote = in_[i_++];
        out_ += '"';
        while (true) {
            if (i_ >= in_.size()) return fail(error, "unterminated string");
            const char c = in_[i_];
            if (c == quote) {
                ++i_;
                out_ += '"';
                return true;
            }
            if (c == '\n' || c == '\r')
                return fail(error, "line break inside a string (use \\n or a backslash at the line end)");
            // Raw U+2028 and U+2029 are allowed in JSON5 (and JSON) strings.
            if (c == '"') {
                out_ += "\\\"";
                ++i_;
                continue;
            }
            if (static_cast<unsigned char>(c) < 0x20) {
                escapeControl(out_, c);
                ++i_;
                continue;
            }
            if (c != '\\') {
                out_ += c;
                ++i_;
                continue;
            }
            if (i_ + 1 >= in_.size()) return fail(error, "unterminated string");
            const char e = in_[i_ + 1];
            i_ += 2;
            switch (e) {
                case '"': case '\\': case '/': case 'b': case 'f': case 'n': case 'r': case 't':
                    out_ += '\\';
                    out_ += e;
                    break;
                case '\'': out_ += '\''; break;
                case 'v': out_ += "\\u000b"; break;
                case '0':
                    if (i_ < in_.size() && isDigit(in_[i_])) return fail(error, "\\0 followed by a digit");
                    out_ += "\\u0000";
                    break;
                case 'x': {
                    if (i_ + 2 > in_.size() || !std::isxdigit(static_cast<unsigned char>(in_[i_])) ||
                        !std::isxdigit(static_cast<unsigned char>(in_[i_ + 1])))
                        return fail(error, "\\x needs two hex digits");
                    out_ += "\\u00";
                    out_ += in_.substr(i_, 2);
                    i_ += 2;
                    break;
                }
                case 'u':
                    out_ += "\\u";  // Its four digits follow as ordinary characters.
                    break;
                case '\n': break;  // Line continuation.
                case '\r':
                    if (i_ < in_.size() && in_[i_] == '\n') ++i_;
                    break;
                default:
                    if (isDigit(e)) return fail(error, std::string("\\") + e + " is not an escape");
                    if (e == '\xE2' && i_ + 1 < in_.size() && in_[i_] == '\x80' && (in_[i_ + 1] == '\xA8' || in_[i_ + 1] == '\xA9')) {
                        i_ += 2;  // Line continuation over U+2028 or U+2029.
                        break;
                    }
                    if (static_cast<unsigned char>(e) < 0x20) escapeControl(out_, e);
                    else out_ += e;  // Any other character stands for itself.
            }
        }
    }
    bool identifier(std::string& error) {
        std::size_t j = i_;
        while (j < in_.size() && isIdentifierPart(in_[j])) ++j;
        const std::string word(in_.substr(i_, j - i_));
        std::size_t k = j;
        if (!skipBlank(k, error)) return false;
        if (k < in_.size() && in_[k] == ':') {
            out_ += '"' + word + '"';  // An unquoted key.
        } else if (word == "true" || word == "false" || word == "null") {
            out_ += word;
        } else if (word == "Infinity" || word == "NaN") {
            return fail(error, word + " is not allowed: values must be finite");
        } else {
            return fail(error, "unexpected word \"" + word + "\"");
        }
        i_ = j;
        return true;
    }
    bool number(std::string& error) {
        std::string sign;
        if (in_[i_] == '+' || in_[i_] == '-') {
            if (in_[i_] == '-') sign = "-";
            ++i_;
        }
        if (i_ >= in_.size()) return fail(error, "a sign without a number");
        if (in_.substr(i_, 8) == "Infinity" || in_.substr(i_, 3) == "NaN")
            return fail(error, "Infinity and NaN are not allowed: values must be finite");
        if (in_[i_] == '0' && i_ + 1 < in_.size() && (in_[i_ + 1] == 'x' || in_[i_ + 1] == 'X')) {
            std::size_t j = i_ + 2;
            std::uint64_t value = 0;
            if (j >= in_.size() || !std::isxdigit(static_cast<unsigned char>(in_[j]))) return fail(error, "0x needs hex digits");
            for (; j < in_.size() && std::isxdigit(static_cast<unsigned char>(in_[j])); ++j) {
                if (value > (~std::uint64_t{0} >> 4)) return fail(error, "hex number too large");
                const char h = static_cast<char>(std::tolower(static_cast<unsigned char>(in_[j])));
                value = value * 16 + static_cast<std::uint64_t>(h <= '9' ? h - '0' : h - 'a' + 10);
            }
            out_ += sign + std::to_string(value);
            i_ = j;
            return numberEnds(error);
        }
        if (!isDigit(in_[i_]) && in_[i_] != '.') return fail(error, "a sign without a number");
        std::string number = sign;
        std::size_t digits = 0;
        if (in_[i_] == '.') number += '0';  // .5 -> 0.5
        while (i_ < in_.size() && isDigit(in_[i_])) { number += in_[i_++]; ++digits; }
        if (i_ < in_.size() && in_[i_] == '.') {
            number += in_[i_++];
            if (i_ >= in_.size() || !isDigit(in_[i_])) number += '0';  // 5. -> 5.0
            while (i_ < in_.size() && isDigit(in_[i_])) { number += in_[i_++]; ++digits; }
        }
        if (digits == 0) return fail(error, "a number needs digits");
        if (i_ < in_.size() && (in_[i_] == 'e' || in_[i_] == 'E')) {
            number += in_[i_++];
            if (i_ < in_.size() && (in_[i_] == '+' || in_[i_] == '-')) number += in_[i_++];
            while (i_ < in_.size() && isDigit(in_[i_])) number += in_[i_++];
        }
        out_ += number;
        return numberEnds(error);
    }

    std::string_view in_;
    std::size_t i_{};
    std::string out_;
};

std::optional<json> parseText(std::string_view text, std::vector<ParseIssue>& issues) {
    // Duplicate keys are errors: nlohmann would silently keep the last value.
    std::vector<std::set<std::string>> seen;
    std::vector<std::string> duplicates;
    const json::parser_callback_t callback = [&](int, json::parse_event_t event, json& parsed) {
        if (event == json::parse_event_t::object_start) seen.emplace_back();
        else if (event == json::parse_event_t::object_end && !seen.empty()) seen.pop_back();
        else if (event == json::parse_event_t::key && !seen.empty() && parsed.is_string()) {
            const auto key = parsed.get<std::string>();
            if (!seen.back().insert(key).second) duplicates.push_back(key);
        }
        return true;
    };
    std::string json5Error;
    const auto strict = Json5(text).convert(json5Error);
    if (!strict) {
        issues.push_back({"/", json5Error});
        return std::nullopt;
    }
    try {
        auto doc = json::parse(strict->begin(), strict->end(), callback, true, true);
        if (!duplicates.empty()) {
            for (const auto& key : duplicates) issues.push_back({"/", "duplicate key \"" + key + "\""});
            return std::nullopt;
        }
        return doc;
    } catch (const json::exception& error) {
        issues.push_back({"/", std::string("malformed JSON: ") + error.what()});
        return std::nullopt;
    }
}

std::string dumpSafe(const ordered_json& d, int indent) {
    return d.dump(indent, ' ', false, ordered_json::error_handler_t::replace);
}

ordered_json optionalU32(const std::optional<std::uint32_t>& v) { return v ? ordered_json(*v) : ordered_json(nullptr); }
ordered_json optionalI64(const std::optional<std::int64_t>& v) { return v ? ordered_json(*v) : ordered_json(nullptr); }


// Pieces shared by race inputs and rosters (G2).
TrackSection readSection(Reader& r, const json& node, const std::string& path, bool surfaces) {
    TrackSection section;
    if (!r.object(node, path, {"sectionId", "kind", "lengthMeters", "laneCount",
                               "innerRadiusMeters", "laneSpacingMeters", "roughness",
                               "obstacles"}))
        return section;
    if (!surfaces)
        for (const char* key : {"roughness", "obstacles"})
            if (node.contains(key)) r.fail(path + "/" + key, "a schema 5 field");
    r.string(node, path, "sectionId", section.sectionId);
    std::string kind;
    r.string(node, path, "kind", kind);
    if (!kind.empty() && !enumFrom(kind, sectionKinds, section.kind)) r.fail(path + "/kind", "unknown section kind");
    r.number(node, path, "lengthMeters", section.lengthMeters);
    r.unsignedInt(node, path, "laneCount", section.laneCount);
    r.number(node, path, "innerRadiusMeters", section.innerRadiusMeters, false);
    r.number(node, path, "laneSpacingMeters", section.laneSpacingMeters, false);
    r.number(node, path, "roughness", section.roughness, false);
    if (const auto* o = r.field(node, path, "obstacles", false)) {
        if (!o->is_array()) r.fail(path + "/obstacles", "expected an array");
        else for (std::size_t k = 0; k < o->size(); ++k) {
            const auto at = path + "/obstacles/" + std::to_string(k);
            const auto& item = (*o)[k];
            TrackObstacle obstacle;
            if (!r.object(item, at, {"obstacleId", "atFraction", "lanes"})) continue;
            r.string(item, at, "obstacleId", obstacle.obstacleId);
            r.number(item, at, "atFraction", obstacle.atFraction);
            if (const auto* lanes = r.field(item, at, "lanes", true)) {
                if (!lanes->is_array()) r.fail(at + "/lanes", "expected an array");
                else for (std::size_t l = 0; l < lanes->size(); ++l) {
                    const auto& lane = (*lanes)[l];
                    if (lane.is_number_unsigned() && lane.get<std::uint64_t>() <= 0xffffffffULL)
                        obstacle.lanes.push_back(static_cast<std::uint32_t>(lane.get<std::uint64_t>()));
                    else if (lane.is_number_integer() && lane.get<std::int64_t>() >= 0 &&
                             lane.get<std::int64_t>() <= 0xffffffffLL)
                        obstacle.lanes.push_back(static_cast<std::uint32_t>(lane.get<std::int64_t>()));
                    else r.fail(at + "/lanes/" + std::to_string(l), "expected a nonnegative integer in range");
                }
            }
            section.obstacles.push_back(std::move(obstacle));
        }
    }
    return section;
}

// H3 (ADR-0025): the worldview, three axes by name; missing axes keep the middle state.
void readWorldview(Reader& r, const json& node, const std::string& path, Worldview& out) {
    const auto* w = r.field(node, path, "worldview", false);
    if (!w) return;
    const auto wpath = path + "/worldview";
    if (!r.object(*w, wpath, {"others", "rules", "emotions"})) return;
    std::string value;
    if (w->contains("others")) {
        r.string(*w, wpath, "others", value);
        if (!enumFrom(value, worldviewOthers, out.others)) r.fail(wpath + "/others", "kind, selfish or evil");
    }
    if (w->contains("rules")) {
        r.string(*w, wpath, "rules", value);
        if (!enumFrom(value, worldviewRules, out.rules)) r.fail(wpath + "/rules", "principled, conformist or chaotic");
    }
    if (w->contains("emotions")) {
        r.string(*w, wpath, "emotions", value);
        if (!enumFrom(value, worldviewEmotions, out.emotions)) r.fail(wpath + "/emotions", "passionate, balanced or quiet");
    }
}

ordered_json worldviewJson(const Worldview& w) {
    return {{"others", nameOf(worldviewOthers, w.others)}, {"rules", nameOf(worldviewRules, w.rules)},
            {"emotions", nameOf(worldviewEmotions, w.emotions)}};
}

// Attributes, skills, traits and worldview of a character (schema 3 fields;
// also a setup's values for one race, H3).
void readCharacterValues(Reader& r, const json& node, const std::string& path, CharacterSnapshot& actor) {
    if (const auto* a = r.field(node, path, "attributes", false)) {
        const auto apath = path + "/attributes";
        if (r.object(*a, apath, {"strength", "agility", "endurance", "temperament", "intelligence", "pride", "will",
                                 "tenderness", "charisma", "beauty"})) {
            auto& t = actor.attributes;
            r.unsignedInt(*a, apath, "strength", t.strength, false);
            r.unsignedInt(*a, apath, "agility", t.agility, false);
            r.unsignedInt(*a, apath, "endurance", t.endurance, false);
            r.unsignedInt(*a, apath, "temperament", t.temperament, false);
            r.unsignedInt(*a, apath, "intelligence", t.intelligence, false);
            r.unsignedInt(*a, apath, "pride", t.pride, false);
            r.unsignedInt(*a, apath, "will", t.will, false);
            r.unsignedInt(*a, apath, "tenderness", t.tenderness, false);
            r.unsignedInt(*a, apath, "charisma", t.charisma, false);
            r.unsignedInt(*a, apath, "beauty", t.beauty, false);
        }
    }
    readWorldview(r, node, path, actor.worldview);
    if (const auto* k = r.field(node, path, "skills", false)) {
        if (!k->is_object()) r.fail(path + "/skills", "expected an object of skill levels");
        else for (const auto& item : k->items()) {
            std::uint32_t level = 0;
            r.unsignedInt(*k, path + "/skills", item.key().c_str(), level);
            actor.skills[item.key()] = level;
        }
    }
    if (const auto* t = r.field(node, path, "traits", false)) {
        if (!t->is_array()) r.fail(path + "/traits", "expected an array");
        else for (std::size_t j = 0; j < t->size(); ++j) {
            if ((*t)[j].is_string()) actor.traits.push_back((*t)[j].get<std::string>());
            else r.fail(path + "/traits/" + std::to_string(j), "expected a string");
        }
    }
}

// A character; `extra` names further keys its document allows (a roster's
// "name"). With `listRole` the role comes from the list it is in and the
// document has no "role" field (rosters).
CharacterSnapshot readCharacter(Reader& r, const json& node, const std::string& path, bool actorsSchema,
                                std::initializer_list<const char*> extra, std::optional<ActorRole> listRole = std::nullopt) {
    CharacterSnapshot actor;
    std::set<std::string> keys{"characterId", "currentStamina", "maxStamina", "attributes", "skills", "traits", "worldview"};
    if (!listRole) keys.insert("role");
    for (const char* key : extra) keys.insert(key);
    if (!node.is_object()) {
        r.fail(path.empty() ? "/" : path, "expected an object");
        return actor;
    }
    for (const auto& item : node.items())
        if (keys.count(item.key()) == 0) r.fail(path + "/" + item.key(), "unknown field");
    if (!actorsSchema)
        for (const char* key : {"attributes", "skills", "traits", "worldview"})
            if (node.contains(key)) r.fail(path + "/" + key, "a schema 3 field");
    r.string(node, path, "characterId", actor.characterId);
    if (listRole) {
        actor.role = *listRole;
    } else {
        std::string role;
        r.string(node, path, "role", role);
        if (!role.empty() && !enumFrom(role, roles, actor.role)) r.fail(path + "/role", "unknown role");
    }
    r.number(node, path, "currentStamina", actor.currentStamina);
    r.number(node, path, "maxStamina", actor.maxStamina);
    readCharacterValues(r, node, path, actor);
    return actor;
}

// `name` (roster only, H2): the type's display name is read into it.
ComponentType readComponentType(Reader& r, const json& node, const std::string& path, std::string* name = nullptr) {
    ComponentType type;
    if (!(name ? r.object(node, path, {"typeId", "kind", "name", "parameters"})
               : r.object(node, path, {"typeId", "kind", "parameters"})))
        return type;
    if (name) {
        r.string(node, path, "name", *name, false);
        if (node.contains("name") && name->empty()) r.fail(path + "/name", "must not be empty (leave it out)");
    }
    r.string(node, path, "typeId", type.typeId);
    std::string kind;
    r.string(node, path, "kind", kind);
    if (!kind.empty() && !enumFrom(kind, componentKinds, type.kind)) r.fail(path + "/kind", "unknown component kind");
    if (const auto* p = r.field(node, path, "parameters", false)) {
        if (!p->is_object()) r.fail(path + "/parameters", "expected an object of numbers");
        else for (const auto& item : p->items()) {
            double value = 0.0;
            r.number(*p, path + "/parameters", item.key().c_str(), value);
            type.parameters[item.key()] = value;
        }
    }
    return type;
}

Relationship readRelationship(Reader& r, const json& node, const std::string& path) {
    Relationship rel;
    if (!r.object(node, path, {"fromId", "toId", "affection", "trust", "respect"})) return rel;
    r.string(node, path, "fromId", rel.fromId);
    r.string(node, path, "toId", rel.toId);
    r.signedInt(node, path, "affection", rel.affection, false);
    r.signedInt(node, path, "trust", rel.trust, false);
    r.signedInt(node, path, "respect", rel.respect, false);
    return rel;
}

} // namespace

Parsed<RaceInput> parseRaceInput(std::string_view text) {
    Parsed<RaceInput> result;
    auto doc = parseText(text, result.issues);
    if (!doc) return result;
    Reader r;
    RaceInput in;
    if (r.object(*doc, "", {"$comment", "schemaVersion", "raceId", "rulesetId", "rulesetVersion", "seed",
                            "tickDurationUs", "maxTicks", "category", "track", "characters", "crews",
                            "componentTypes", "relationships"})) {
        const json& d = *doc;
        r.unsignedInt(d, "", "schemaVersion", in.schemaVersion);
        const bool decisionsSchema = in.schemaVersion >= input_schema_version_decisions;
        if (!decisionsSchema && d.contains("relationships")) r.fail("/relationships", "relationships is a schema 4 field");
        const bool actorsSchema = in.schemaVersion >= input_schema_version_actors;
        if (!actorsSchema && d.contains("componentTypes")) r.fail("/componentTypes", "componentTypes is a schema 3 field");
        r.string(d, "", "raceId", in.raceId);
        r.string(d, "", "rulesetId", in.rulesetId);
        r.unsignedInt(d, "", "rulesetVersion", in.rulesetVersion);
        r.unsignedInt(d, "", "seed", in.seed);
        r.unsignedInt(d, "", "tickDurationUs", in.tickDurationUs);
        r.unsignedInt(d, "", "maxTicks", in.maxTicks);
        std::uint32_t category = 0;
        r.unsignedInt(d, "", "category", category);
        if (category == 1 || category == 2 || category == 4) in.category = static_cast<Category>(category);
        else if (d.contains("category")) r.fail("/category", "category must be 1, 2 or 4");
        if (const auto* t = r.field(d, "", "track", true);
            t && r.object(*t, "/track", {"trackId", "laps", "laneCount", "sections"})) {
            r.string(*t, "/track", "trackId", in.track.trackId);
            r.unsignedInt(*t, "/track", "laps", in.track.laps);
            r.unsignedInt(*t, "/track", "laneCount", in.track.laneCount, false);
            if (const auto* s = r.field(*t, "/track", "sections", true)) {
                if (!s->is_array()) r.fail("/track/sections", "expected an array");
                else for (std::size_t i = 0; i < s->size(); ++i) {
                    const auto path = "/track/sections/" + std::to_string(i);
                    const auto& node = (*s)[i];
                    in.track.sections.push_back(readSection(r, node, path, in.schemaVersion >= input_schema_version_sections));
                }
            }
        }
        if (const auto* c = r.field(d, "", "characters", true)) {
            if (!c->is_array()) r.fail("/characters", "expected an array");
            else for (std::size_t i = 0; i < c->size(); ++i) {
                const auto path = "/characters/" + std::to_string(i);
                const auto& node = (*c)[i];
                in.characters.push_back(readCharacter(r, node, path, actorsSchema, {}));
            }
        }
        if (const auto* c = r.field(d, "", "crews", true)) {
            if (!c->is_array()) r.fail("/crews", "expected an array");
            else for (std::size_t i = 0; i < c->size(); ++i) {
                const auto path = "/crews/" + std::to_string(i);
                const auto& node = (*c)[i];
                CrewEntry crew;
                if (!r.object(node, path, {"crewId", "driverId", "horseIds", "startLane", "startRow", "frameTypeId",
                                           "runningGearTypeId", "harnessTypeId", "controlMode", "plan"})) continue;
                if (!decisionsSchema && node.contains("plan")) r.fail(path + "/plan", "a schema 4 field");
                if (const auto* p = r.field(node, path, "plan", false); p && r.object(*p, path + "/plan", {"pace", "risk"})) {
                    r.number(*p, path + "/plan", "pace", crew.plan.pace, false);
                    r.signedInt(*p, path + "/plan", "risk", crew.plan.risk, false);
                }
                r.string(node, path, "crewId", crew.crewId);
                r.string(node, path, "driverId", crew.driverId);
                if (const auto* h = r.field(node, path, "horseIds", true)) {
                    if (!h->is_array()) r.fail(path + "/horseIds", "expected an array");
                    else for (std::size_t j = 0; j < h->size(); ++j) {
                        if ((*h)[j].is_string()) crew.horseIds.push_back((*h)[j].get<std::string>());
                        else r.fail(path + "/horseIds/" + std::to_string(j), "expected a string");
                    }
                }
                r.unsignedInt(node, path, "startLane", crew.startLane);
                r.unsignedInt(node, path, "startRow", crew.startRow, false);
                r.string(node, path, "frameTypeId", crew.frameTypeId);
                r.string(node, path, "runningGearTypeId", crew.runningGearTypeId);
                r.string(node, path, "harnessTypeId", crew.harnessTypeId);
                std::string mode;
                r.string(node, path, "controlMode", mode);
                if (!mode.empty() && !enumFrom(mode, controlModes, crew.controlMode)) r.fail(path + "/controlMode", "unknown control mode");
                in.crews.push_back(std::move(crew));
            }
        }
        if (const auto* c = r.field(d, "", "componentTypes", false)) {
            if (!c->is_array()) r.fail("/componentTypes", "expected an array");
            else for (std::size_t i = 0; i < c->size(); ++i) {
                const auto path = "/componentTypes/" + std::to_string(i);
                const auto& node = (*c)[i];
                in.componentTypes.push_back(readComponentType(r, node, path));
            }
        }
        if (const auto* c = r.field(d, "", "relationships", false)) {
            if (!c->is_array()) r.fail("/relationships", "expected an array");
            else for (std::size_t i = 0; i < c->size(); ++i) {
                const auto path = "/relationships/" + std::to_string(i);
                const auto& node = (*c)[i];
                in.relationships.push_back(readRelationship(r, node, path));
            }
        }
    }
    result.issues = std::move(r.issues);
    if (result.issues.empty()) result.value = std::move(in);
    return result;
}

Parsed<Ruleset> parseRuleset(std::string_view text) {
    Parsed<Ruleset> result;
    auto doc = parseText(text, result.issues);
    if (!doc) return result;
    Reader r;
    Ruleset rules;
    if (r.object(*doc, "", {"$comment", "rulesetId", "rulesetVersion", "maxSpeedMps", "horseTopSpeedMps", "accelerationMps2", "brakingMps2",
                            "cornerLateralAccelMps2", "crewLengthMeters", "startRowGapMeters", "followGapMeters",
                            "finishTieUs", "laneChangeDurationUs",
                            "decisionRetryUs", "minContactSeverityMps", "wreckLengthMeters", "obstacleLookaheadMeters"})) {
        const json& d = *doc;
        r.string(d, "", "rulesetId", rules.rulesetId);
        r.unsignedInt(d, "", "rulesetVersion", rules.rulesetVersion);
        r.number(d, "", "maxSpeedMps", rules.maxSpeedMps);
        r.number(d, "", "horseTopSpeedMps", rules.horseTopSpeedMps);
        r.number(d, "", "accelerationMps2", rules.accelerationMps2);
        r.number(d, "", "brakingMps2", rules.brakingMps2);
        r.number(d, "", "cornerLateralAccelMps2", rules.cornerLateralAccelMps2);
        if (const auto* lengths = r.field(d, "", "crewLengthMeters", true)) {
            if (!lengths->is_array() || lengths->size() != 3) r.fail("/crewLengthMeters", "expected [one, two, four] numbers");
            else for (std::size_t i = 0; i < 3; ++i) {
                if ((*lengths)[i].is_number()) rules.crewLengthMeters[i] = (*lengths)[i].get<double>();
                else r.fail("/crewLengthMeters/" + std::to_string(i), "expected a number");
            }
        }
        r.number(d, "", "startRowGapMeters", rules.startRowGapMeters);
        r.number(d, "", "followGapMeters", rules.followGapMeters);
        r.unsignedInt(d, "", "finishTieUs", rules.finishTieUs);
        r.unsignedInt(d, "", "laneChangeDurationUs", rules.laneChangeDurationUs);
        r.unsignedInt(d, "", "decisionRetryUs", rules.decisionRetryUs);
        r.number(d, "", "minContactSeverityMps", rules.minContactSeverityMps);
        r.number(d, "", "wreckLengthMeters", rules.wreckLengthMeters);
        r.number(d, "", "obstacleLookaheadMeters", rules.obstacleLookaheadMeters);
    }
    result.issues = std::move(r.issues);
    if (result.issues.empty()) result.value = std::move(rules);
    return result;
}

Parsed<policies::ScriptedPlan> parseScriptedPlan(std::string_view text) {
    Parsed<policies::ScriptedPlan> result;
    auto doc = parseText(text, result.issues);
    if (!doc) return result;
    Reader r;
    policies::ScriptedPlan plan;
    if (r.object(*doc, "", {"$comment", "defaultSpeedMps", "crews"})) {
        r.number(*doc, "", "defaultSpeedMps", plan.defaultSpeedMps, false);
        if (const auto* crews = r.field(*doc, "", "crews", false)) {
            if (!crews->is_object()) r.fail("/crews", "expected an object keyed by crewId");
            else for (const auto& item : crews->items()) {
                const auto path = "/crews/" + item.key();
                policies::CrewScript script;
                if (!r.object(item.value(), path, {"defaultSpeedMps", "sectionSpeedMps", "sectionLane", "laneChangeMode"})) continue;
                r.number(item.value(), path, "defaultSpeedMps", script.defaultSpeedMps, false);
                if (const auto* sections = r.field(item.value(), path, "sectionSpeedMps", false)) {
                    if (!sections->is_object()) r.fail(path + "/sectionSpeedMps", "expected an object keyed by sectionId");
                    else for (const auto& s : sections->items()) {
                        if (s.value().is_number()) script.sectionSpeedMps[s.key()] = s.value().get<double>();
                        else r.fail(path + "/sectionSpeedMps/" + s.key(), "expected a number");
                    }
                }
                if (const auto* lanes = r.field(item.value(), path, "sectionLane", false)) {
                    if (!lanes->is_object()) r.fail(path + "/sectionLane", "expected an object keyed by sectionId");
                    else for (const auto& l : lanes->items()) {
                        if (l.value().is_number_unsigned() && l.value().get<std::uint64_t>() < 32)
                            script.sectionLane[l.key()] = static_cast<std::uint32_t>(l.value().get<std::uint64_t>());
                        else r.fail(path + "/sectionLane/" + l.key(), "expected a lane index 0..31");
                    }
                }
                std::string mode;
                r.string(item.value(), path, "laneChangeMode", mode, false);
                if (mode == "forced") script.laneChangeMode = LaneChangeMode::forced;
                else if (!mode.empty() && mode != "careful") r.fail(path + "/laneChangeMode", "expected careful or forced");
                plan.crews[item.key()] = std::move(script);
            }
        }
    }
    auto speedOk = [&](double v, const std::string& path) {
        if (!std::isfinite(v) || v < 0.0) r.fail(path, "speed must be finite and nonnegative");
    };
    speedOk(plan.defaultSpeedMps, "/defaultSpeedMps");
    for (const auto& [crewId, script] : plan.crews) {
        speedOk(script.defaultSpeedMps, "/crews/" + crewId + "/defaultSpeedMps");
        for (const auto& [sectionId, v] : script.sectionSpeedMps)
            speedOk(v, "/crews/" + crewId + "/sectionSpeedMps/" + sectionId);
    }
    result.issues = std::move(r.issues);
    if (result.issues.empty()) result.value = std::move(plan);
    return result;
}

namespace {
ordered_json sectionJson(const TrackSection& s) {
    ordered_json section;
    section["sectionId"] = s.sectionId;
    section["kind"] = nameOf(sectionKinds, s.kind);
    section["lengthMeters"] = s.lengthMeters;
    section["laneCount"] = s.laneCount;
    if (s.innerRadiusMeters != 0.0 || s.laneSpacingMeters != 0.0) {
        section["innerRadiusMeters"] = s.innerRadiusMeters;
        section["laneSpacingMeters"] = s.laneSpacingMeters;
    }
    if (s.roughness != 0.0) section["roughness"] = s.roughness;
    if (!s.obstacles.empty()) {
        section["obstacles"] = ordered_json::array();
        for (const auto& o : s.obstacles)
            section["obstacles"].push_back({{"obstacleId", o.obstacleId}, {"atFraction", o.atFraction}, {"lanes", o.lanes}});
    }
    return section;
}

ordered_json characterJson(const CharacterSnapshot& a, bool actorsSchema, bool withRole) {
    ordered_json actor{{"characterId", a.characterId}};
    if (withRole) actor["role"] = nameOf(roles, a.role);
    actor["currentStamina"] = a.currentStamina;
    actor["maxStamina"] = a.maxStamina;
    if (actorsSchema) {
        const auto& t = a.attributes;
        actor["attributes"] = {{"strength", t.strength}, {"agility", t.agility}, {"endurance", t.endurance},
                               {"temperament", t.temperament}, {"intelligence", t.intelligence},
                               {"pride", t.pride}, {"will", t.will}};
        // H3: only when set, so documents written before keep their bytes.
        if (t.tenderness != 3) actor["attributes"]["tenderness"] = t.tenderness;
        if (t.charisma != 3) actor["attributes"]["charisma"] = t.charisma;
        if (t.beauty != 3) actor["attributes"]["beauty"] = t.beauty;
        if (!a.skills.empty()) {
            ordered_json skills = ordered_json::object();
            for (const auto& [skill, level] : a.skills) skills[skill] = level;
            actor["skills"] = std::move(skills);
        }
        if (!a.traits.empty()) actor["traits"] = a.traits;
        if (!a.worldview.isDefault()) actor["worldview"] = worldviewJson(a.worldview);
    }
    return actor;
}

ordered_json componentTypeJson(const ComponentType& type) {
    ordered_json parameters = ordered_json::object();
    for (const auto& [name, value] : type.parameters) parameters[name] = value;
    return {{"typeId", type.typeId}, {"kind", nameOf(componentKinds, type.kind)}, {"parameters", std::move(parameters)}};
}

ordered_json relationshipJson(const Relationship& r) {
    return {{"fromId", r.fromId}, {"toId", r.toId}, {"affection", r.affection}, {"trust", r.trust}, {"respect", r.respect}};
}
} // namespace

std::string writeRaceInput(const RaceInput& in) {
    ordered_json d;
    d["schemaVersion"] = in.schemaVersion;
    d["raceId"] = in.raceId;
    d["rulesetId"] = in.rulesetId;
    d["rulesetVersion"] = in.rulesetVersion;
    d["seed"] = in.seed;
    d["tickDurationUs"] = in.tickDurationUs;
    d["maxTicks"] = in.maxTicks;
    d["category"] = static_cast<unsigned>(in.category);
    ordered_json track;
    track["trackId"] = in.track.trackId;
    track["laps"] = in.track.laps;
    if (in.schemaVersion >= input_schema_version_lanes) track["laneCount"] = in.track.laneCount;
    track["sections"] = ordered_json::array();
    for (const auto& s : in.track.sections) track["sections"].push_back(sectionJson(s));
    d["track"] = std::move(track);
    d["characters"] = ordered_json::array();
    const bool actorsSchema = in.schemaVersion >= input_schema_version_actors;
    for (const auto& a : in.characters) {
        d["characters"].push_back(characterJson(a, actorsSchema, true));
    }
    d["crews"] = ordered_json::array();
    for (const auto& c : in.crews) {
        ordered_json crew;
        crew["crewId"] = c.crewId;
        crew["driverId"] = c.driverId;
        crew["horseIds"] = c.horseIds;
        crew["startLane"] = c.startLane;
        if (in.schemaVersion >= input_schema_version_lanes) crew["startRow"] = c.startRow;
        crew["frameTypeId"] = c.frameTypeId;
        crew["runningGearTypeId"] = c.runningGearTypeId;
        crew["harnessTypeId"] = c.harnessTypeId;
        crew["controlMode"] = nameOf(controlModes, c.controlMode);
        if (in.schemaVersion >= input_schema_version_decisions) crew["plan"] = {{"pace", c.plan.pace}, {"risk", c.plan.risk}};
        d["crews"].push_back(std::move(crew));
    }
    if (actorsSchema) {
        d["componentTypes"] = ordered_json::array();
        for (const auto& type : in.componentTypes) d["componentTypes"].push_back(componentTypeJson(type));
    }
    if (in.schemaVersion >= input_schema_version_decisions) {
        d["relationships"] = ordered_json::array();
        for (const auto& r : in.relationships) d["relationships"].push_back(relationshipJson(r));
    }
    return dumpSafe(d, 2) + "\n";
}

std::string writeOutcome(const RaceOutcome& out) {
    ordered_json d;
    d["kind"] = "race-outcome";
    d["schemaVersion"] = out.outcomeSchemaVersion;
    d["raceId"] = out.raceId;
    d["inputRulesetId"] = out.inputRulesetId;
    d["inputRulesetVersion"] = out.inputRulesetVersion;
    d["rulesetId"] = out.rulesetId;
    d["rulesetVersion"] = out.rulesetVersion;
    d["seed"] = out.seed;
    d["ticks"] = out.ticks;
    char digest[17];
    static const char* hex = "0123456789abcdef";
    for (int i = 0; i < 16; ++i) digest[i] = hex[(out.digest >> (60 - 4 * i)) & 0xfu];
    digest[16] = '\0';
    d["digest"] = std::string(digest);
    d["result"] = out.result == RaceResult::stoppedByCrash ? "stopped_by_crash" : "finished";
    d["classification"] = ordered_json::array();
    for (const auto& c : out.classification) {
        ordered_json entry;
        entry["crewId"] = c.crewId;
        entry["status"] = std::string(toString(c.status));
        if (c.dnfReason != DnfReason::none) entry["dnfReason"] = std::string(toString(c.dnfReason));
        entry["place"] = optionalU32(c.place);
        entry["finishTimeUs"] = optionalI64(c.finishTimeUs);
        d["classification"].push_back(std::move(entry));
    }
    d["actors"] = ordered_json::array();
    for (const auto& a : out.actors)
        d["actors"].push_back({{"characterId", a.characterId}, {"finalStamina", a.finalStamina},
                               {"incapacitated", a.incapacitated}, {"dead", a.dead}});
    d["injuries"] = ordered_json::array();
    for (const auto& i : out.injuries)
        d["injuries"].push_back({{"characterId", i.characterId}, {"crewId", i.crewId}, {"injuryId", i.injuryId},
                                 {"severity", i.severity}, {"incidentId", i.incidentId}, {"tick", i.tick}});
    d["deaths"] = ordered_json::array();
    for (const auto& x : out.deaths)
        d["deaths"].push_back({{"characterId", x.characterId}, {"crewId", x.crewId}, {"incidentId", x.incidentId},
                               {"tick", x.tick}});
    d["equipment"] = ordered_json::array();
    for (const auto& e : out.equipment) {
        ordered_json item{{"crewId", e.crewId}, {"frameCondition", e.frameCondition},
                          {"runningGearCondition", e.runningGearCondition}, {"harnessCondition", e.harnessCondition}};
        item["failed"] = e.failed ? ordered_json(nameOf(componentKinds, *e.failed)) : ordered_json(nullptr);
        d["equipment"].push_back(std::move(item));
    }
    return dumpSafe(d, 2) + "\n";
}

std::string writeEventLine(const RaceEvent& e) {
    ordered_json d;
    d["sequence"] = e.sequence;
    d["tick"] = e.tick;
    d["timeUs"] = e.timeUs;
    d["type"] = std::string(toString(e.type));
    if (!e.crewId.empty()) d["crewId"] = e.crewId;
    if (!e.sectionId.empty()) d["sectionId"] = e.sectionId;
    if (e.type == EventType::lap_completed || e.type == EventType::finish_crossed ||
        e.type == EventType::section_entered) d["lap"] = e.lap;
    if (e.lane) d["lane"] = *e.lane;
    if (!e.reason.empty()) d["reason"] = e.reason;
    if (!e.otherCrewId.empty()) d["otherCrewId"] = e.otherCrewId;
    if (e.incidentId != 0) d["incidentId"] = e.incidentId;
    if (e.type == EventType::contact) d["severityMps"] = e.severityMps;
    if (!e.actorId.empty()) d["actorId"] = e.actorId;
    if (!e.obstacleId.empty()) d["obstacleId"] = e.obstacleId;
    return dumpSafe(d, -1);
}

Parsed<ActionCatalog> parseActionCatalog(std::string_view text) {
    Parsed<ActionCatalog> result;
    auto doc = parseText(text, result.issues);
    if (!doc) return result;
    Reader r;
    ActionCatalog catalog;
    catalog.actions.clear();
    if (r.object(*doc, "", {"$comment", "kind", "schemaVersion", "catalogId", "version", "actions"})) {
        const json& d = *doc;
        std::string kind;
        r.string(d, "", "kind", kind);
        if (!kind.empty() && kind != "race-action-catalog") r.fail("/kind", "expected race-action-catalog");
        std::uint32_t schema = 0;
        r.unsignedInt(d, "", "schemaVersion", schema);
        if (d.contains("schemaVersion") && schema != 1) r.fail("/schemaVersion", "supported catalogue schema is 1");
        r.string(d, "", "catalogId", catalog.catalogId);
        r.unsignedInt(d, "", "version", catalog.version);
        if (const auto* a = r.field(d, "", "actions", true)) {
            if (!a->is_array()) r.fail("/actions", "expected an array");
            else for (std::size_t i = 0; i < a->size(); ++i) {
                const auto path = "/actions/" + std::to_string(i);
                const auto& node = (*a)[i];
                ActionDefinition action;
                if (!r.object(node, path, {"actionId", "actor", "base", "requirements", "factors", "traitBonus", "effects"})) continue;
                r.string(node, path, "actionId", action.actionId);
                std::string actor;
                r.string(node, path, "actor", actor);
                if (!actor.empty() && !enumFrom(actor, roles, action.actor)) r.fail(path + "/actor", "expected driver or horse");
                r.number(node, path, "base", action.base, false);
                if (const auto* q = r.field(node, path, "requirements", false)) {
                    if (!q->is_array()) r.fail(path + "/requirements", "expected an array");
                    else for (std::size_t j = 0; j < q->size(); ++j) {
                        Requirement req{};
                        if ((*q)[j].is_string() && requirementFrom((*q)[j].get<std::string>(), req)) action.requirements.push_back(req);
                        else r.fail(path + "/requirements/" + std::to_string(j), "unknown requirement");
                    }
                }
                if (const auto* f = r.field(node, path, "factors", false)) {
                    if (!f->is_array()) r.fail(path + "/factors", "expected an array");
                    else for (std::size_t j = 0; j < f->size(); ++j) {
                        const auto fpath = path + "/factors/" + std::to_string(j);
                        ActionFactor factor;
                        if (!r.object((*f)[j], fpath, {"source", "key", "weight", "primary"})) continue;
                        std::string source;
                        r.string((*f)[j], fpath, "source", source);
                        if (!source.empty() && !factorSourceFrom(source, factor.source)) r.fail(fpath + "/source", "unknown factor source");
                        r.string((*f)[j], fpath, "key", factor.key);
                        r.signedInt((*f)[j], fpath, "weight", factor.weight);
                        r.boolean((*f)[j], fpath, "primary", factor.primary, false);
                        action.factors.push_back(std::move(factor));
                    }
                }
                if (const auto* t = r.field(node, path, "traitBonus", false)) {
                    if (!t->is_object()) r.fail(path + "/traitBonus", "expected an object of numbers");
                    else for (const auto& item : t->items()) {
                        double bonus = 0.0;
                        r.number(*t, path + "/traitBonus", item.key().c_str(), bonus);
                        action.traitBonus[item.key()] = bonus;
                    }
                }
                if (const auto* e = r.field(node, path, "effects", false)) {
                    if (!e->is_array()) r.fail(path + "/effects", "expected an array");
                    else for (std::size_t j = 0; j < e->size(); ++j) {
                        const auto epath = path + "/effects/" + std::to_string(j);
                        ActionEffect effect;
                        if (!r.object((*e)[j], epath, {"kind", "value"})) continue;
                        std::string k;
                        r.string((*e)[j], epath, "kind", k);
                        if (!k.empty() && !effectKindFrom(k, effect.kind)) r.fail(epath + "/kind", "unknown effect");
                        r.number((*e)[j], epath, "value", effect.value, false);
                        action.effects.push_back(effect);
                    }
                }
                catalog.actions.push_back(std::move(action));
            }
        }
    }
    result.issues = std::move(r.issues);
    if (result.issues.empty()) {
        // "actions[0].factors[1].weight" -> "/actions/0/factors/1/weight".
        auto pointer = [](const std::string& field) {
            std::string out = "/";
            for (const char c : field) {
                if (c == '[' || c == '.') out += '/';
                else if (c != ']') out += c;
            }
            return out;
        };
        for (const auto& issue : validateCatalog(catalog)) result.issues.push_back({pointer(issue.field), issue.message});
        if (result.issues.empty()) result.value = std::move(catalog);
    }
    return result;
}

Parsed<InjuryCatalog> parseInjuryCatalog(std::string_view text) {
    Parsed<InjuryCatalog> result;
    auto doc = parseText(text, result.issues);
    if (!doc) return result;
    Reader r;
    InjuryCatalog catalog;
    catalog.injuries.clear();
    if (r.object(*doc, "", {"$comment", "kind", "schemaVersion", "catalogId", "version", "injuries"})) {
        const json& d = *doc;
        std::string kind;
        r.string(d, "", "kind", kind);
        if (!kind.empty() && kind != "race-injury-catalog") r.fail("/kind", "expected race-injury-catalog");
        std::uint32_t schema = 0;
        r.unsignedInt(d, "", "schemaVersion", schema);
        if (d.contains("schemaVersion") && schema != 1) r.fail("/schemaVersion", "supported injury catalogue schema is 1");
        r.string(d, "", "catalogId", catalog.catalogId);
        r.unsignedInt(d, "", "version", catalog.version);
        if (const auto* a = r.field(d, "", "injuries", true)) {
            if (!a->is_array()) r.fail("/injuries", "expected an array");
            else for (std::size_t i = 0; i < a->size(); ++i) {
                const auto path = "/injuries/" + std::to_string(i);
                const auto& node = (*a)[i];
                InjuryDefinition injury;
                if (!r.object(node, path, {"injuryId", "severity", "minRisk", "roles", "speedFactor", "handlingFactor",
                                           "pain", "incapacitates"})) continue;
                r.string(node, path, "injuryId", injury.injuryId);
                r.unsignedInt(node, path, "severity", injury.severity);
                r.number(node, path, "minRisk", injury.minRisk);
                if (const auto* roleList = r.field(node, path, "roles", true)) {
                    if (!roleList->is_array()) r.fail(path + "/roles", "expected an array");
                    else for (std::size_t j = 0; j < roleList->size(); ++j) {
                        ActorRole role{};
                        if ((*roleList)[j].is_string() && enumFrom((*roleList)[j].get<std::string>(), roles, role))
                            injury.roles.push_back(role);
                        else r.fail(path + "/roles/" + std::to_string(j), "expected driver or horse");
                    }
                }
                r.number(node, path, "speedFactor", injury.speedFactor, false);
                r.number(node, path, "handlingFactor", injury.handlingFactor, false);
                r.number(node, path, "pain", injury.pain, false);
                r.boolean(node, path, "incapacitates", injury.incapacitates, false);
                catalog.injuries.push_back(std::move(injury));
            }
        }
    }
    result.issues = std::move(r.issues);
    if (result.issues.empty()) {
        for (const auto& issue : validateInjuryCatalog(catalog)) {
            std::string out = "/";
            for (const char c : issue.field) {
                if (c == '[' || c == '.') out += '/';
                else if (c != ']') out += c;
            }
            result.issues.push_back({out, issue.message});
        }
        if (result.issues.empty()) result.value = std::move(catalog);
    }
    return result;
}

std::string writeInjuryCatalog(const InjuryCatalog& catalog) {
    ordered_json d;
    d["kind"] = "race-injury-catalog";
    d["schemaVersion"] = 1;
    d["catalogId"] = catalog.catalogId;
    d["version"] = catalog.version;
    d["injuries"] = ordered_json::array();
    for (const auto& i : catalog.injuries) {
        ordered_json roleNames = ordered_json::array();
        for (const auto r : i.roles) roleNames.push_back(nameOf(roles, r));
        d["injuries"].push_back({{"injuryId", i.injuryId}, {"severity", i.severity}, {"minRisk", i.minRisk},
                                 {"roles", std::move(roleNames)}, {"speedFactor", i.speedFactor},
                                 {"handlingFactor", i.handlingFactor}, {"pain", i.pain},
                                 {"incapacitates", i.incapacitates}});
    }
    return dumpSafe(d, 2) + "\n";
}

std::string writeActionCatalog(const ActionCatalog& catalog) {
    ordered_json d;
    d["kind"] = "race-action-catalog";
    d["schemaVersion"] = 1;
    d["catalogId"] = catalog.catalogId;
    d["version"] = catalog.version;
    d["actions"] = ordered_json::array();
    for (const auto& a : catalog.actions) {
        ordered_json action;
        action["actionId"] = a.actionId;
        action["actor"] = nameOf(roles, a.actor);
        action["base"] = a.base;
        action["requirements"] = ordered_json::array();
        for (const auto q : a.requirements) action["requirements"].push_back(std::string(toString(q)));
        action["factors"] = ordered_json::array();
        for (const auto& f : a.factors)
            action["factors"].push_back({{"source", std::string(toString(f.source))}, {"key", f.key},
                                         {"weight", f.weight}, {"primary", f.primary}});
        if (!a.traitBonus.empty()) {
            ordered_json traits = ordered_json::object();
            for (const auto& [t, b] : a.traitBonus) traits[t] = b;
            action["traitBonus"] = std::move(traits);
        }
        action["effects"] = ordered_json::array();
        for (const auto& e : a.effects)
            action["effects"].push_back({{"kind", std::string(toString(e.kind))}, {"value", e.value}});
        d["actions"].push_back(std::move(action));
    }
    return dumpSafe(d, 2) + "\n";
}

Parsed<PlayerCommand> parseCommandLine(std::string_view line) {
    Parsed<PlayerCommand> result;
    auto doc = parseText(line, result.issues);
    if (!doc) return result;
    Reader r;
    PlayerCommand command;
    if (r.object(*doc, "", {"tick", "crewId", "kind", "value"})) {
        r.unsignedInt(*doc, "", "tick", command.tick, false);
        r.string(*doc, "", "crewId", command.crewId);
        std::string kind;
        r.string(*doc, "", "kind", kind);
        if (kind == "action") command.kind = CommandKind::action;
        else if (kind == "signal") command.kind = CommandKind::signal;
        else if (!kind.empty()) r.fail("/kind", "expected action or signal");
        r.string(*doc, "", "value", command.value);
    }
    result.issues = std::move(r.issues);
    if (result.issues.empty()) result.value = std::move(command);
    return result;
}

Parsed<std::vector<PlayerCommand>> parseCommands(std::string_view text) {
    Parsed<std::vector<PlayerCommand>> result;
    std::vector<PlayerCommand> commands;
    std::vector<std::size_t> lines;
    std::size_t lineNo = 0, start = 0;
    while (start <= text.size()) {
        const auto end = text.find('\n', start);
        const auto line = text.substr(start, end == std::string_view::npos ? std::string_view::npos : end - start);
        ++lineNo;
        if (line.find_first_not_of(" \t\r") != std::string_view::npos) {
            auto parsed = parseCommandLine(line);
            for (auto& issue : parsed.issues) result.issues.push_back({"line " + std::to_string(lineNo) + issue.path, issue.message});
            if (parsed.ok()) {
                commands.push_back(std::move(*parsed.value));
                lines.push_back(lineNo);
            }
        }
        if (end == std::string_view::npos) break;
        start = end + 1;
    }
    for (std::size_t i = 1; i < commands.size(); ++i)
        if (commands[i].tick < commands[i - 1].tick)
            result.issues.push_back({"line " + std::to_string(lines[i]), "commands must be in tick order"});
    if (result.issues.empty()) result.value = std::move(commands);
    return result;
}

std::string writeCommandLine(const PlayerCommand& c) {
    ordered_json d;
    d["tick"] = c.tick;
    d["crewId"] = c.crewId;
    d["kind"] = std::string(toString(c.kind));
    d["value"] = c.value;
    return dumpSafe(d, -1);
}

namespace {
ordered_json evaluationJson(const ActionEvaluation& e, bool withContributions) {
    ordered_json d;
    d["actionId"] = e.actionId;
    d["available"] = e.available;
    if (e.failed) d["failed"] = std::string(toString(*e.failed));
    d["utility"] = e.utility;
    d["probability"] = e.probability;
    if (withContributions && !e.contributions.empty()) {
        d["factors"] = ordered_json::array();
        for (const auto& c : e.contributions)
            d["factors"].push_back({{"source", c.source}, {"value", c.value}, {"contribution", c.contribution}});
    }
    return d;
}
} // namespace

std::string writeTraceLine(const DecisionTrace& t) {
    ordered_json d;
    d["tick"] = t.tick;
    d["crewId"] = t.crewId;
    d["actorId"] = t.actorId;
    d["actor"] = nameOf(roles, t.actor);
    d["chosen"] = t.chosen;
    d["byCommand"] = t.byCommand;
    d["alternatives"] = ordered_json::array();
    for (const auto& e : t.alternatives) d["alternatives"].push_back(evaluationJson(e, true));
    return dumpSafe(d, -1);
}

std::string writePendingLine(const PendingDecision& p) {
    ordered_json d;
    d["kind"] = "decision";
    d["tick"] = p.tick;
    d["crewId"] = p.crewId;
    d["options"] = ordered_json::array();
    for (const auto& e : p.options) {
        auto o = evaluationJson(e, false);
        o.erase("probability");
        d["options"].push_back(std::move(o));
    }
    return dumpSafe(d, -1);
}


namespace {
std::string hex16(std::uint64_t v) {
    static const char* digits = "0123456789abcdef";
    std::string out(16, '0');
    for (int i = 0; i < 16; ++i) out[static_cast<std::size_t>(i)] = digits[(v >> (60 - 4 * i)) & 0xfu];
    return out;
}
bool fromHex16(const std::string& text, std::uint64_t& out) {
    if (text.size() != 16) return false;
    std::uint64_t v = 0;
    for (const char c : text) {
        v <<= 4;
        if (c >= '0' && c <= '9') v |= static_cast<std::uint64_t>(c - '0');
        else if (c >= 'a' && c <= 'f') v |= static_cast<std::uint64_t>(c - 'a' + 10);
        else return false;
    }
    out = v;
    return true;
}
void hexField(Reader& r, const json& node, const std::string& path, const char* name, std::uint64_t& out) {
    std::string text;
    r.string(node, path, name, text);
    if (node.contains(name) && node[name].is_string() && !fromHex16(text, out))
        r.fail(path + "/" + name, "expected 16 lowercase hex digits");
}
ordered_json commandsJson(const std::vector<PlayerCommand>& commands) {
    ordered_json a = ordered_json::array();
    for (const auto& c : commands)
        a.push_back({{"tick", c.tick}, {"crewId", c.crewId}, {"kind", std::string(toString(c.kind))}, {"value", c.value}});
    return a;
}
void readCommands(Reader& r, const json& node, const std::string& path, const char* name, std::vector<PlayerCommand>& out) {
    const auto* a = r.field(node, path, name, true);
    if (!a) return;
    if (!a->is_array()) {
        r.fail(path + "/" + name, "expected an array");
        return;
    }
    for (std::size_t i = 0; i < a->size(); ++i) {
        auto parsed = parseCommandLine((*a)[i].dump());
        for (const auto& issue : parsed.issues)
            r.fail(path + "/" + name + "/" + std::to_string(i) + (issue.path == "/" ? "" : issue.path), issue.message);
        if (parsed.ok()) out.push_back(std::move(*parsed.value));
    }
    for (std::size_t i = 1; i < out.size(); ++i)
        if (out[i].tick < out[i - 1].tick) r.fail(path + "/" + name + "/" + std::to_string(i), "commands must be in tick order");
}
template<class T>
void readNested(Reader& r, const json& node, const char* name, Parsed<T> (*parse)(std::string_view), T& out) {
    const auto* v = r.field(node, "", name, true);
    if (!v) return;
    auto parsed = parse(v->dump());
    for (const auto& issue : parsed.issues) r.fail("/" + std::string(name) + (issue.path == "/" ? "" : issue.path), issue.message);
    if (parsed.ok()) out = std::move(*parsed.value);
}
} // namespace

std::string writeRuleset(const Ruleset& rules) {
    ordered_json d;
    d["rulesetId"] = rules.rulesetId;
    d["rulesetVersion"] = rules.rulesetVersion;
    d["maxSpeedMps"] = rules.maxSpeedMps;
    d["horseTopSpeedMps"] = rules.horseTopSpeedMps;
    d["accelerationMps2"] = rules.accelerationMps2;
    d["brakingMps2"] = rules.brakingMps2;
    d["cornerLateralAccelMps2"] = rules.cornerLateralAccelMps2;
    d["crewLengthMeters"] = rules.crewLengthMeters;
    d["startRowGapMeters"] = rules.startRowGapMeters;
    d["followGapMeters"] = rules.followGapMeters;
    d["finishTieUs"] = rules.finishTieUs;
    d["laneChangeDurationUs"] = rules.laneChangeDurationUs;
    d["decisionRetryUs"] = rules.decisionRetryUs;
    d["minContactSeverityMps"] = rules.minContactSeverityMps;
    d["wreckLengthMeters"] = rules.wreckLengthMeters;
    d["obstacleLookaheadMeters"] = rules.obstacleLookaheadMeters;
    return dumpSafe(d, 2) + "\n";
}

std::string writeCheckpoint(const Checkpoint& cp) {
    ordered_json d;
    d["kind"] = "race-checkpoint";
    d["schemaVersion"] = cp.schemaVersion;
    d["raceId"] = cp.raceId;
    d["inputFingerprint"] = hex16(cp.inputFingerprint);
    d["rulesFingerprint"] = hex16(cp.rulesFingerprint);
    d["catalogFingerprint"] = hex16(cp.catalogFingerprint);
    d["injuriesFingerprint"] = hex16(cp.injuriesFingerprint);
    d["policyId"] = cp.policyId;
    d["settingsId"] = cp.settingsId;
    d["tick"] = cp.tick;
    d["inTick"] = cp.inTick;
    d["journal"] = commandsJson(cp.journal);
    d["pendingSignals"] = commandsJson(cp.pendingSignals);
    d["digest"] = hex16(cp.digest);
    d["pendingDigest"] = hex16(cp.pendingDigest);
    return dumpSafe(d, 2) + "\n";
}

Parsed<Checkpoint> parseCheckpoint(std::string_view text) {
    Parsed<Checkpoint> result;
    auto doc = parseText(text, result.issues);
    if (!doc) return result;
    Reader r;
    Checkpoint cp;
    if (r.object(*doc, "", {"kind", "schemaVersion", "raceId", "inputFingerprint", "rulesFingerprint", "catalogFingerprint",
                            "injuriesFingerprint", "policyId", "settingsId", "tick", "inTick", "journal", "pendingSignals",
                            "digest", "pendingDigest"})) {
        const json& d = *doc;
        std::string kind;
        r.string(d, "", "kind", kind);
        if (d.contains("kind") && kind != "race-checkpoint") r.fail("/kind", "expected race-checkpoint");
        r.unsignedInt(d, "", "schemaVersion", cp.schemaVersion);
        if (d.contains("schemaVersion") && cp.schemaVersion != checkpoint_schema_version)
            r.fail("/schemaVersion", "supported checkpoint schema is 1");
        r.string(d, "", "raceId", cp.raceId);
        hexField(r, d, "", "inputFingerprint", cp.inputFingerprint);
        hexField(r, d, "", "rulesFingerprint", cp.rulesFingerprint);
        hexField(r, d, "", "catalogFingerprint", cp.catalogFingerprint);
        hexField(r, d, "", "injuriesFingerprint", cp.injuriesFingerprint);
        r.string(d, "", "policyId", cp.policyId);
        r.string(d, "", "settingsId", cp.settingsId);
        r.unsignedInt(d, "", "tick", cp.tick);
        r.boolean(d, "", "inTick", cp.inTick);
        readCommands(r, d, "", "journal", cp.journal);
        readCommands(r, d, "", "pendingSignals", cp.pendingSignals);
        hexField(r, d, "", "digest", cp.digest);
        hexField(r, d, "", "pendingDigest", cp.pendingDigest);
        for (std::size_t i = 0; i < cp.pendingSignals.size(); ++i)
            if (cp.pendingSignals[i].kind != CommandKind::signal)
                r.fail("/pendingSignals/" + std::to_string(i) + "/kind", "expected signal");
    }
    result.issues = std::move(r.issues);
    if (result.issues.empty()) result.value = std::move(cp);
    return result;
}

std::string writeReplayRecord(const ReplayRecord& rec) {
    ordered_json d;
    d["kind"] = "race-replay";
    d["schemaVersion"] = 1;
    d["policy"] = rec.policy;
    d["policyId"] = rec.policyId;
    d["settingsId"] = rec.settingsId;
    d["input"] = ordered_json::parse(writeRaceInput(rec.input));
    d["rules"] = ordered_json::parse(writeRuleset(rec.rules));
    d["catalog"] = ordered_json::parse(writeActionCatalog(rec.catalog));
    d["injuries"] = ordered_json::parse(writeInjuryCatalog(rec.injuries));
    d["commands"] = commandsJson(rec.commands);
    d["digest"] = hex16(rec.digest);
    return dumpSafe(d, 2) + "\n";
}

Parsed<ReplayRecord> parseReplayRecord(std::string_view text) {
    Parsed<ReplayRecord> result;
    auto doc = parseText(text, result.issues);
    if (!doc) return result;
    Reader r;
    ReplayRecord rec;
    if (r.object(*doc, "", {"kind", "schemaVersion", "policy", "policyId", "settingsId", "input", "rules", "catalog",
                            "injuries", "commands", "digest"})) {
        const json& d = *doc;
        std::string kind;
        r.string(d, "", "kind", kind);
        if (d.contains("kind") && kind != "race-replay") r.fail("/kind", "expected race-replay");
        std::uint32_t schema = 0;
        r.unsignedInt(d, "", "schemaVersion", schema);
        if (d.contains("schemaVersion") && schema != 1) r.fail("/schemaVersion", "supported replay schema is 1");
        r.string(d, "", "policy", rec.policy);
        if (d.contains("policy") && rec.policy != "utility" && rec.policy != "greedy")
            r.fail("/policy", "expected utility or greedy");
        r.string(d, "", "policyId", rec.policyId);
        r.string(d, "", "settingsId", rec.settingsId);
        readNested(r, d, "input", parseRaceInput, rec.input);
        readNested(r, d, "rules", parseRuleset, rec.rules);
        readNested(r, d, "catalog", parseActionCatalog, rec.catalog);
        readNested(r, d, "injuries", parseInjuryCatalog, rec.injuries);
        readCommands(r, d, "", "commands", rec.commands);
        hexField(r, d, "", "digest", rec.digest);
    }
    result.issues = std::move(r.issues);
    if (result.issues.empty()) result.value = std::move(rec);
    return result;
}

std::string writeBatchSummary(const BatchSummary& s, const std::vector<BatchRace>& races) {
    ordered_json d;
    d["kind"] = "race-batch";
    d["schemaVersion"] = 1;
    d["races"] = s.races;
    d["completed"] = s.completed;
    d["faulted"] = s.faulted;
    d["invalid"] = s.invalid;
    d["injuries"] = s.injuries;
    d["deaths"] = s.deaths;
    d["crews"] = ordered_json::array();
    for (const auto& c : s.crews) {
        ordered_json dnf = ordered_json::object();
        for (const auto& [reason, n] : c.dnf) dnf[reason] = n;
        d["crews"].push_back({{"crewId", c.crewId}, {"starts", c.starts}, {"wins", c.wins}, {"podiums", c.podiums},
                              {"finishes", c.finishes}, {"meanPlace", c.meanPlace},
                              {"meanFinishSeconds", c.meanFinishSeconds}, {"dnf", std::move(dnf)}});
    }
    d["seeds"] = ordered_json::array();
    for (const auto& r : races) {
        ordered_json entry{{"seed", r.seed}, {"status", std::string(toString(r.status))}, {"digest", hex16(r.digest)}};
        if (!r.issues.empty()) entry["issue"] = std::string(toString(r.issues.front().code));
        if (r.outcome) {  // Every crew in first place (shared places count); empty when nobody finished.
            entry["winners"] = ordered_json::array();
            for (const auto& c : r.outcome->classification)
                if (c.place && *c.place == 1) entry["winners"].push_back(c.crewId);
        }
        d["seeds"].push_back(std::move(entry));
    }
    return dumpSafe(d, 2) + "\n";
}

namespace {
// A roster track, also a setup's own track (H1, ADR-0023).
roster::RosterTrack readRosterTrack(Reader& r, const json& node, const std::string& path) {
    roster::RosterTrack track;
    if (r.object(node, path, {"trackId", "name", "laps", "laneCount", "sections"})) {
        r.string(node, path, "trackId", track.track.trackId);
        r.string(node, path, "name", track.name, false);
        r.unsignedInt(node, path, "laps", track.track.laps);
        r.unsignedInt(node, path, "laneCount", track.track.laneCount);
        if (const auto* sections = r.field(node, path, "sections", true)) {
            if (!sections->is_array()) r.fail(path + "/sections", "expected an array");
            else for (std::size_t k = 0; k < sections->size(); ++k)
                track.track.sections.push_back(
                    readSection(r, (*sections)[k], path + "/sections/" + std::to_string(k), true));
        }
    }
    return track;
}
} // namespace


// ---- G2: roster and race setup (ADR-0019) -----------------------------------

Parsed<roster::Roster> parseRoster(std::string_view text) {
    Parsed<roster::Roster> result;
    auto doc = parseText(text, result.issues);
    if (!doc) return result;
    Reader r;
    roster::Roster out;
    if (r.object(*doc, "", {"$comment", "kind", "schemaVersion", "rosterId", "drivers", "horses", "chariots",
                            "componentTypes", "tracks", "raceTypes", "relationships", "skills", "traits"})) {
        const json& d = *doc;
        std::string kind;
        r.string(d, "", "kind", kind);
        if (d.contains("kind") && kind != "race-roster") r.fail("/kind", "expected race-roster");
        r.unsignedInt(d, "", "schemaVersion", out.schemaVersion);
        r.string(d, "", "rosterId", out.rosterId);
        auto list = [&](const char* key, std::vector<roster::RosterCharacter>& into, ActorRole role) {
            if (const auto* c = r.field(d, "", key, true)) {
                if (!c->is_array()) r.fail(std::string("/") + key, "expected an array");
                else for (std::size_t i = 0; i < c->size(); ++i) {
                    const auto path = std::string("/") + key + "/" + std::to_string(i);
                    const auto& node = (*c)[i];
                    roster::RosterCharacter entry;
                    entry.character = readCharacter(r, node, path, true, {"name"}, role);
                    if (node.is_object()) r.string(node, path, "name", entry.name, false);
                    into.push_back(std::move(entry));
                }
            }
        };
        list("drivers", out.drivers, ActorRole::driver);
        list("horses", out.horses, ActorRole::horse);
        if (const auto* c = r.field(d, "", "chariots", false)) {
            if (!c->is_array()) r.fail("/chariots", "expected an array");
            else for (std::size_t i = 0; i < c->size(); ++i) {
                const auto path = "/chariots/" + std::to_string(i);
                const auto& node = (*c)[i];
                roster::Chariot chariot;
                if (r.object(node, path, {"chariotId", "name", "frameTypeId", "runningGearTypeId", "harnessTypeId"})) {
                    r.string(node, path, "chariotId", chariot.chariotId);
                    r.string(node, path, "name", chariot.name, false);
                    r.string(node, path, "frameTypeId", chariot.frameTypeId);
                    r.string(node, path, "runningGearTypeId", chariot.runningGearTypeId);
                    r.string(node, path, "harnessTypeId", chariot.harnessTypeId);
                }
                out.chariots.push_back(std::move(chariot));
            }
        }
        if (const auto* c = r.field(d, "", "componentTypes", true)) {
            if (!c->is_array()) r.fail("/componentTypes", "expected an array");
            else for (std::size_t i = 0; i < c->size(); ++i) {
                std::string name;
                out.componentTypes.push_back(readComponentType(r, (*c)[i], "/componentTypes/" + std::to_string(i), &name));
                if (!name.empty()) out.componentNames[out.componentTypes.back().typeId] = name;
            }
        }
        if (const auto* c = r.field(d, "", "tracks", true)) {
            if (!c->is_array()) r.fail("/tracks", "expected an array");
            else for (std::size_t i = 0; i < c->size(); ++i) {
                const auto path = "/tracks/" + std::to_string(i);
                const auto& node = (*c)[i];
                out.tracks.push_back(readRosterTrack(r, node, path));
            }
        }
        if (const auto* c = r.field(d, "", "raceTypes", true)) {
            if (!c->is_array()) r.fail("/raceTypes", "expected an array");
            else for (std::size_t i = 0; i < c->size(); ++i) {
                const auto path = "/raceTypes/" + std::to_string(i);
                const auto& node = (*c)[i];
                roster::RaceType type;
                if (r.object(node, path, {"raceTypeId", "name", "category", "laps", "maxCrews"})) {
                    r.string(node, path, "raceTypeId", type.raceTypeId);
                    r.string(node, path, "name", type.name, false);
                    std::uint32_t category = 0;
                    r.unsignedInt(node, path, "category", category);
                    if (category == 1 || category == 2 || category == 4) type.category = static_cast<Category>(category);
                    else if (node.contains("category")) r.fail(path + "/category", "category must be 1, 2 or 4");
                    r.unsignedInt(node, path, "laps", type.laps, false);
                    r.unsignedInt(node, path, "maxCrews", type.maxCrews, false);
                }
                out.raceTypes.push_back(std::move(type));
            }
        }
        if (const auto* c = r.field(d, "", "relationships", false)) {
            if (!c->is_array()) r.fail("/relationships", "expected an array");
            else for (std::size_t i = 0; i < c->size(); ++i)
                out.relationships.push_back(readRelationship(r, (*c)[i], "/relationships/" + std::to_string(i)));
        }
        // H3 (ADR-0025): skill and trait lists.
        for (const auto& [key, idKey, list] : {std::tuple{"skills", "skillId", &out.skills},
                                               std::tuple{"traits", "traitId", &out.traits}}) {
            const auto* c = r.field(d, "", key, false);
            if (!c) continue;
            const std::string base = std::string("/") + key;
            if (!c->is_array()) {
                r.fail(base, "expected an array");
                continue;
            }
            for (std::size_t i = 0; i < c->size(); ++i) {
                const auto path = base + "/" + std::to_string(i);
                const auto& node = (*c)[i];
                roster::CatalogEntry e;
                if (r.object(node, path, {idKey, "name", "roles"})) {
                    r.string(node, path, idKey, e.id);
                    r.string(node, path, "name", e.name, false);
                    if (const auto* roleList = r.field(node, path, "roles", true)) {
                        if (!roleList->is_array()) r.fail(path + "/roles", "expected an array");
                        else for (std::size_t k = 0; k < roleList->size(); ++k) {
                            ActorRole role{};
                            if (!(*roleList)[k].is_string() || !enumFrom((*roleList)[k].get<std::string>(), roles, role))
                                r.fail(path + "/roles/" + std::to_string(k), "driver or horse");
                            else e.roles.push_back(role);
                        }
                    }
                }
                list->push_back(std::move(e));
            }
        }
    }
    result.issues = std::move(r.issues);
    if (result.issues.empty()) result.value = std::move(out);
    return result;
}

namespace {
roster::RaceSetup readRaceSetup(Reader& r, const json& node, const std::string& path) {
    roster::RaceSetup out;
    if (r.object(node, path, {"$comment", "kind", "schemaVersion", "raceId", "raceTypeId", "trackId", "track", "laps", "seed",
                            "tickDurationUs", "maxTicks", "rulesetId", "rulesetVersion", "crews", "characters",
                            "relationships"})) {
        const json& d = node;
        std::string kind;
        r.string(d, path, "kind", kind);
        if (d.contains("kind") && kind != "race-setup") r.fail(path + "/kind", "expected race-setup");
        r.unsignedInt(d, path, "schemaVersion", out.schemaVersion);
        r.string(d, path, "raceId", out.raceId);
        r.string(d, path, "raceTypeId", out.raceTypeId);
        // A roster track by ID, or a track of the setup's own (exactly one).
        if (const auto* t = r.field(d, path, "track", false)) out.track = readRosterTrack(r, *t, path + "/track");
        if (out.track && d.contains("trackId")) r.fail(path + "/trackId", "give either trackId or track, not both");
        else r.string(d, path, "trackId", out.trackId, !out.track);
        if (d.contains("laps")) {
            std::uint32_t laps = 0;
            r.unsignedInt(d, path, "laps", laps);
            out.laps = laps;
        }
        r.unsignedInt(d, path, "seed", out.seed);
        r.unsignedInt(d, path, "tickDurationUs", out.tickDurationUs, false);
        r.unsignedInt(d, path, "maxTicks", out.maxTicks, false);
        r.string(d, path, "rulesetId", out.rulesetId, false);
        r.unsignedInt(d, path, "rulesetVersion", out.rulesetVersion, false);
        if (const auto* c = r.field(d, path, "crews", true)) {
            if (!c->is_array()) r.fail(path + "/crews", "expected an array");
            else for (std::size_t i = 0; i < c->size(); ++i) {
                const auto crewPath = path + "/crews/" + std::to_string(i);
                const auto& cnode = (*c)[i];
                roster::SetupCrew crew;
                if (r.object(cnode, crewPath, {"crewId", "driverId", "horseIds", "chariotId", "frameTypeId",
                                          "runningGearTypeId", "harnessTypeId", "controlMode", "plan",
                                          "startLane", "startRow"})) {
                    r.string(cnode, crewPath, "crewId", crew.crewId, false);
                    if (cnode.contains("crewId") && crew.crewId.empty()) r.fail(crewPath + "/crewId", "must not be empty (leave it out for the default)");
                    r.string(cnode, crewPath, "driverId", crew.driverId);
                    if (const auto* h = r.field(cnode, crewPath, "horseIds", true)) {
                        if (!h->is_array()) r.fail(crewPath + "/horseIds", "expected an array");
                        else for (std::size_t j = 0; j < h->size(); ++j) {
                            if ((*h)[j].is_string()) crew.horseIds.push_back((*h)[j].get<std::string>());
                            else r.fail(crewPath + "/horseIds/" + std::to_string(j), "expected a string");
                        }
                    }
                    // A roster chariot, or the three parts (H2, ADR-0024).
                    r.string(cnode, crewPath, "chariotId", crew.chariotId, false);
                    r.string(cnode, crewPath, "frameTypeId", crew.frameTypeId, false);
                    r.string(cnode, crewPath, "runningGearTypeId", crew.runningGearTypeId, false);
                    r.string(cnode, crewPath, "harnessTypeId", crew.harnessTypeId, false);
                    for (const char* key : {"chariotId", "frameTypeId", "runningGearTypeId", "harnessTypeId"})
                        if (cnode.contains(key) && cnode[key].is_string() && cnode[key].get<std::string>().empty())
                            r.fail(crewPath + "/" + key, "must not be empty (leave it out)");
                    std::string mode;
                    r.string(cnode, crewPath, "controlMode", mode, false);
                    if (!mode.empty() && !enumFrom(mode, controlModes, crew.controlMode))
                        r.fail(crewPath + "/controlMode", "unknown control mode");
                    if (const auto* p = r.field(cnode, crewPath, "plan", false); p && r.object(*p, crewPath + "/plan", {"pace", "risk"})) {
                        r.number(*p, crewPath + "/plan", "pace", crew.plan.pace, false);
                        r.signedInt(*p, crewPath + "/plan", "risk", crew.plan.risk, false);
                    }
                    for (auto [key, slot] : {std::pair{"startLane", &crew.startLane}, std::pair{"startRow", &crew.startRow}}) {
                        if (!cnode.contains(key)) continue;
                        std::uint32_t value = 0;
                        r.unsignedInt(cnode, crewPath, key, value);
                        *slot = value;
                    }
                }
                out.crews.push_back(std::move(crew));
            }
        }
        // H4 (ADR-0026): relationships for this race, pair by pair.
        if (const auto* c = r.field(d, path, "relationships", false)) {
            if (!c->is_array()) r.fail(path + "/relationships", "expected an array");
            else for (std::size_t i = 0; i < c->size(); ++i)
                out.relationships.push_back(
                    readRelationship(r, (*c)[i], path + "/relationships/" + std::to_string(i)));
        }
        // H3 (ADR-0025): characters' values for this race.
        if (const auto* c = r.field(d, path, "characters", false)) {
            if (!c->is_array()) r.fail(path + "/characters", "expected an array");
            else for (std::size_t i = 0; i < c->size(); ++i) {
                const auto opath = path + "/characters/" + std::to_string(i);
                const auto& node = (*c)[i];
                roster::CharacterOverride o;
                if (r.object(node, opath, {"characterId", "attributes", "skills", "traits", "worldview"})) {
                    r.string(node, opath, "characterId", o.characterId);
                    // A setup gives a field whole (it replaces the roster's):
                    // every attribute and every worldview axis, so a missing
                    // one never silently becomes 3 or the middle state.
                    auto whole = [&](const char* key, std::initializer_list<const char*> names) {
                        if (!node.contains(key) || !node[key].is_object()) return;
                        for (const char* name : names)
                            if (!node[key].contains(name))
                                r.fail(opath + "/" + key + "/" + name, "a setup gives this field whole");
                    };
                    whole("attributes", {"strength", "agility", "endurance", "temperament", "intelligence", "pride",
                                         "will", "tenderness", "charisma", "beauty"});
                    whole("worldview", {"others", "rules", "emotions"});
                    CharacterSnapshot values;
                    readCharacterValues(r, node, opath, values);
                    if (node.contains("attributes")) o.attributes = values.attributes;
                    if (node.contains("skills")) o.skills = values.skills;
                    if (node.contains("traits")) o.traits = values.traits;
                    if (node.contains("worldview")) o.worldview = values.worldview;
                }
                out.characters.push_back(std::move(o));
            }
        }
    }
    return out;
}
} // namespace

Parsed<std::vector<Relationship>> parseRelations(std::string_view text) {
    Parsed<std::vector<Relationship>> result;
    auto doc = parseText(text, result.issues);
    if (!doc) return result;
    Reader r;
    std::vector<Relationship> out;
    if (r.object(*doc, "", {"$comment", "kind", "schemaVersion", "relationships"})) {
        const json& d = *doc;
        std::string kind;
        r.string(d, "", "kind", kind);
        if (kind != "race-relations") r.fail("/kind", "expected race-relations");
        std::uint32_t schema = 0;
        r.unsignedInt(d, "", "schemaVersion", schema);
        if (d.contains("schemaVersion") && schema != 1) r.fail("/schemaVersion", "supported relations schema version is 1");
        if (const auto* c = r.field(d, "", "relationships", true)) {
            if (!c->is_array()) r.fail("/relationships", "expected an array");
            else for (std::size_t i = 0; i < c->size(); ++i)
                out.push_back(readRelationship(r, (*c)[i], "/relationships/" + std::to_string(i)));
        }
    }
    result.issues = std::move(r.issues);
    if (result.issues.empty()) result.value = std::move(out);
    return result;
}

std::string writeRelations(const std::vector<Relationship>& relationships) {
    ordered_json d;
    d["kind"] = "race-relations";
    d["schemaVersion"] = 1;
    d["relationships"] = ordered_json::array();
    for (const auto& r : relationships) d["relationships"].push_back(relationshipJson(r));
    return dumpSafe(d, 2) + "\n";
}

Parsed<roster::RaceSetup> parseRaceSetup(std::string_view text) {
    Parsed<roster::RaceSetup> result;
    auto doc = parseText(text, result.issues);
    if (!doc) return result;
    Reader r;
    auto out = readRaceSetup(r, *doc, "");
    result.issues = std::move(r.issues);
    if (result.issues.empty()) result.value = std::move(out);
    return result;
}

namespace {
ordered_json rosterTrackJson(const roster::RosterTrack& t) {
    ordered_json track{{"trackId", t.track.trackId}, {"name", t.name}, {"laps", t.track.laps},
                       {"laneCount", t.track.laneCount}, {"sections", ordered_json::array()}};
    for (const auto& s : t.track.sections) track["sections"].push_back(sectionJson(s));
    return track;
}
} // namespace

std::string writeRoster(const roster::Roster& roster, bool oneLine) {
    ordered_json d;
    d["kind"] = "race-roster";
    d["schemaVersion"] = roster.schemaVersion;
    d["rosterId"] = roster.rosterId;
    for (const auto& [key, list] : {std::pair{"drivers", &roster.drivers}, std::pair{"horses", &roster.horses}}) {
        d[key] = ordered_json::array();
        for (const auto& c : *list) {
            auto entry = characterJson(c.character, true, false);
            entry["name"] = c.name;
            d[key].push_back(std::move(entry));
        }
    }
    d["chariots"] = ordered_json::array();
    for (const auto& c : roster.chariots)
        d["chariots"].push_back({{"chariotId", c.chariotId}, {"name", c.name}, {"frameTypeId", c.frameTypeId},
                                 {"runningGearTypeId", c.runningGearTypeId}, {"harnessTypeId", c.harnessTypeId}});
    d["componentTypes"] = ordered_json::array();
    for (const auto& t : roster.componentTypes) {
        auto type = componentTypeJson(t);
        if (const auto name = roster.componentNames.find(t.typeId); name != roster.componentNames.end()) {
            ordered_json named{{"typeId", type["typeId"]}, {"kind", type["kind"]}, {"name", name->second}};
            if (type.contains("parameters")) named["parameters"] = type["parameters"];
            type = std::move(named);
        }
        d["componentTypes"].push_back(std::move(type));
    }
    d["tracks"] = ordered_json::array();
    for (const auto& t : roster.tracks) d["tracks"].push_back(rosterTrackJson(t));
    d["raceTypes"] = ordered_json::array();
    for (const auto& r : roster.raceTypes) {
        ordered_json type{{"raceTypeId", r.raceTypeId}, {"name", r.name}, {"category", static_cast<unsigned>(r.category)}};
        if (r.laps > 0) type["laps"] = r.laps;
        if (r.maxCrews > 0) type["maxCrews"] = r.maxCrews;
        d["raceTypes"].push_back(std::move(type));
    }
    d["relationships"] = ordered_json::array();
    for (const auto& r : roster.relationships) d["relationships"].push_back(relationshipJson(r));
    for (const auto& [key, idKey, list] : {std::tuple{"skills", "skillId", &roster.skills},
                                           std::tuple{"traits", "traitId", &roster.traits}}) {
        if (list->empty()) continue;
        d[key] = ordered_json::array();
        for (const auto& e : *list) {
            ordered_json entry{{idKey, e.id}};
            if (!e.name.empty()) entry["name"] = e.name;
            entry["roles"] = ordered_json::array();
            for (const auto role : e.roles) entry["roles"].push_back(nameOf(roles, role));
            d[key].push_back(std::move(entry));
        }
    }
    return oneLine ? dumpSafe(d, -1) : dumpSafe(d, 2) + "\n";
}

std::string writeRaceSetup(const roster::RaceSetup& setup) {
    ordered_json d;
    d["kind"] = "race-setup";
    d["schemaVersion"] = setup.schemaVersion;
    d["raceId"] = setup.raceId;
    d["raceTypeId"] = setup.raceTypeId;
    // Both are written when both are set, so a reader refuses them again.
    if (!setup.trackId.empty() || !setup.track) d["trackId"] = setup.trackId;
    if (setup.track) d["track"] = rosterTrackJson(*setup.track);
    if (setup.laps) d["laps"] = *setup.laps;
    d["seed"] = setup.seed;
    d["tickDurationUs"] = setup.tickDurationUs;
    if (setup.maxTicks > 0) d["maxTicks"] = setup.maxTicks;
    d["rulesetId"] = setup.rulesetId;
    d["rulesetVersion"] = setup.rulesetVersion;
    d["crews"] = ordered_json::array();
    for (const auto& c : setup.crews) {
        ordered_json crew;
        if (!c.crewId.empty()) crew["crewId"] = c.crewId;
        crew["driverId"] = c.driverId;
        crew["horseIds"] = c.horseIds;
        if (!c.chariotId.empty()) crew["chariotId"] = c.chariotId;
        if (!c.frameTypeId.empty()) crew["frameTypeId"] = c.frameTypeId;
        if (!c.runningGearTypeId.empty()) crew["runningGearTypeId"] = c.runningGearTypeId;
        if (!c.harnessTypeId.empty()) crew["harnessTypeId"] = c.harnessTypeId;
        crew["controlMode"] = nameOf(controlModes, c.controlMode);
        crew["plan"] = {{"pace", c.plan.pace}, {"risk", c.plan.risk}};
        if (c.startLane) crew["startLane"] = *c.startLane;
        if (c.startRow) crew["startRow"] = *c.startRow;
        d["crews"].push_back(std::move(crew));
    }
    if (!setup.characters.empty()) {
        d["characters"] = ordered_json::array();
        for (const auto& o : setup.characters) {
            ordered_json entry{{"characterId", o.characterId}};
            if (o.attributes) {
                const auto& t = *o.attributes;
                entry["attributes"] = {{"strength", t.strength}, {"agility", t.agility}, {"endurance", t.endurance},
                                       {"beauty", t.beauty}, {"tenderness", t.tenderness}, {"temperament", t.temperament},
                                       {"intelligence", t.intelligence}, {"pride", t.pride}, {"will", t.will},
                                       {"charisma", t.charisma}};
            }
            if (o.skills) {
                entry["skills"] = ordered_json::object();
                for (const auto& [skill, level] : *o.skills) entry["skills"][skill] = level;
            }
            if (o.traits) entry["traits"] = *o.traits;
            if (o.worldview) entry["worldview"] = worldviewJson(*o.worldview);
            d["characters"].push_back(std::move(entry));
        }
    }
    if (!setup.relationships.empty()) {
        d["relationships"] = ordered_json::array();
        for (const auto& r : setup.relationships) d["relationships"].push_back(relationshipJson(r));
    }
    return dumpSafe(d, 2) + "\n";
}


// ---- G3: race-session/1 (ADR-0020) ------------------------------------------

Parsed<SessionCommand> parseSessionCommand(std::string_view line) {
    Parsed<SessionCommand> result;
    auto doc = parseText(line, result.issues);
    if (!doc) return result;
    Reader r;
    SessionCommand out;
    const json& d = *doc;
    if (!d.is_object()) {
        r.fail("/", "expected an object");
    } else {
        std::string cmd;
        const auto issuesBefore = r.issues.size();
        r.string(d, "", "cmd", cmd);
        const bool cmdRead = r.issues.size() == issuesBefore;
        if (cmd == "start") {
            out.kind = SessionCommandKind::start;
            if (r.object(d, "", {"cmd", "setup"}))
                if (const auto* setup = r.field(d, "", "setup", true)) out.setup = readRaceSetup(r, *setup, "/setup");
        } else if (cmd == "step") {
            out.kind = SessionCommandKind::step;
            if (r.object(d, "", {"cmd", "ticks"})) {
                const auto before = r.issues.size();
                r.unsignedInt(d, "", "ticks", out.ticks);
                if (r.issues.size() == before && out.ticks == 0) r.fail("/ticks", "a step runs at least one tick");
            }
        } else if (cmd == "action" || cmd == "signal") {
            out.kind = cmd == "action" ? SessionCommandKind::action : SessionCommandKind::signal;
            if (r.object(d, "", {"cmd", "crewId", "value"})) {
                r.string(d, "", "crewId", out.crewId);
                r.string(d, "", "value", out.value);
            }
        } else if (cmd == "quit") {
            out.kind = SessionCommandKind::quit;
            r.object(d, "", {"cmd"});
        } else if (cmdRead) {
            r.fail("/cmd", "unknown command");
        }
    }
    result.issues = std::move(r.issues);
    if (result.issues.empty()) result.value = std::move(out);
    return result;
}

std::string writeSessionCommand(const SessionCommand& c) {
    ordered_json d;
    switch (c.kind) {
        case SessionCommandKind::start:
            d["cmd"] = "start";
            if (c.setup) d["setup"] = ordered_json::parse(writeRaceSetup(*c.setup));
            break;
        case SessionCommandKind::step:
            d["cmd"] = "step";
            d["ticks"] = c.ticks;
            break;
        case SessionCommandKind::action:
        case SessionCommandKind::signal:
            d["cmd"] = c.kind == SessionCommandKind::action ? "action" : "signal";
            d["crewId"] = c.crewId;
            d["value"] = c.value;
            break;
        case SessionCommandKind::quit: d["cmd"] = "quit"; break;
    }
    return dumpSafe(d, -1);
}

std::string sessionCommandName(std::string_view line) {
    std::vector<ParseIssue> issues;
    const auto doc = parseText(line, issues);
    if (!doc || !doc->is_object() || !doc->contains("cmd") || !(*doc)["cmd"].is_string()) return "unknown";
    const auto cmd = (*doc)["cmd"].get<std::string>();
    for (const char* known : {"start", "step", "action", "signal", "quit"})
        if (cmd == known) return cmd;
    return "unknown";
}

std::string writeSessionHello(const roster::Roster& roster, std::uint64_t stepTicks, bool fullRoster) {
    ordered_json d;
    d["kind"] = "session.hello";
    d["protocol"] = "race-session";
    d["schemaVersion"] = session_schema_version;
    d["stepTicks"] = stepTicks;
    d["rosterView"] = fullRoster ? "full" : "public";
    auto full = ordered_json::parse(writeRoster(roster, true));
    if (fullRoster) {
        d["roster"] = std::move(full);
    } else {
        ordered_json view;
        view["rosterId"] = full["rosterId"];
        // H3 (ADR-0025): the pre-start window shows and edits every
        // character's values, so they come whole; in the race the
        // presentation scope still hides other crews' values.
        view["drivers"] = std::move(full["drivers"]);
        view["horses"] = std::move(full["horses"]);
        if (full.contains("skills")) view["skills"] = std::move(full["skills"]);
        if (full.contains("traits")) view["traits"] = std::move(full["traits"]);
        // H4 (ADR-0026): the relationships too, for the characters panel.
        view["relationships"] = std::move(full["relationships"]);
        view["chariots"] = std::move(full["chariots"]);
        // Equipment is known to everyone (H2): types, names and parameters.
        view["componentTypes"] = std::move(full["componentTypes"]);
        view["tracks"] = std::move(full["tracks"]);
        view["raceTypes"] = std::move(full["raceTypes"]);
        d["roster"] = std::move(view);
    }
    return dumpSafe(d, -1);
}

std::string writeSessionStarted(const RaceInput& input, const std::vector<StableId>& playerCrews) {
    ordered_json d;
    d["kind"] = "session.started";
    d["raceId"] = input.raceId;
    d["tickDurationUs"] = input.tickDurationUs;
    d["playerCrews"] = playerCrews;
    return dumpSafe(d, -1);
}

std::string writeSessionDecision(const PendingDecision& p) {
    ordered_json d;
    d["kind"] = "session.decision";
    d["tick"] = p.tick;
    d["crewId"] = p.crewId;
    d["options"] = ordered_json::array();
    for (const auto& e : p.options) {
        auto o = evaluationJson(e, false);
        o.erase("probability");
        d["options"].push_back(std::move(o));
    }
    return dumpSafe(d, -1);
}

std::string writeSessionPaused(std::uint64_t tick, std::string_view reason) {
    ordered_json d;
    d["kind"] = "session.paused";
    d["tick"] = tick;
    d["reason"] = std::string(reason);
    return dumpSafe(d, -1);
}

std::string writeSessionAccepted(std::string_view command) {
    ordered_json d;
    d["kind"] = "session.accepted";
    d["cmd"] = std::string(command);
    return dumpSafe(d, -1);
}

std::string writeSessionRejected(std::string_view command, std::string_view reason, const std::vector<std::string>& issues) {
    ordered_json d;
    d["kind"] = "session.rejected";
    d["cmd"] = std::string(command);
    d["reason"] = std::string(reason);
    if (!issues.empty()) d["issues"] = issues;
    return dumpSafe(d, -1);
}

std::string writeSessionOutcome(const RaceOutcome& outcome) {
    ordered_json d;
    d["kind"] = "session.outcome";
    d["outcome"] = ordered_json::parse(writeOutcome(outcome));
    return dumpSafe(d, -1);
}

} // namespace chariot::race::json
