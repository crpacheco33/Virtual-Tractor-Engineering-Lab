#include "vtel/json_util.hpp"

#include <cctype>
#include <sstream>

namespace vtel {

std::string json_escape(const std::string& value) {
    std::string out;
    out.reserve(value.size());
    for (const char ch : value) {
        switch (ch) {
            case '\\':
                out += "\\\\";
                break;
            case '"':
                out += "\\\"";
                break;
            case '\n':
                out += "\\n";
                break;
            default:
                out += ch;
                break;
        }
    }
    return out;
}

std::string telemetry_to_json(const TelemetryRecord& record) {
    std::ostringstream out;
    out << '{'
        << "\"schema_version\":" << record.schema_version << ','
        << "\"run_id\":\"" << json_escape(record.run_id) << "\","
        << "\"source_id\":\"" << json_escape(record.source_id) << "\","
        << "\"sequence\":\"" << json_escape(record.sequence) << "\","
        << "\"simulation_time_ns\":\"" << json_escape(record.simulation_time_ns) << "\","
        << "\"signal\":\"" << json_escape(record.signal) << "\","
        << "\"value\":" << record.value << ','
        << "\"unit\":\"" << json_escape(record.unit) << "\","
        << "\"quality\":\"" << json_escape(record.quality) << "\","
        << "\"provenance\":\"" << json_escape(record.provenance) << "\""
        << '}';
    return out.str();
}

std::optional<std::map<std::string, std::string>> parse_flat_json_object(const std::string& text) {
    std::map<std::string, std::string> object;
    std::size_t i = 0;
    auto skip_ws = [&]() {
        while (i < text.size() && std::isspace(static_cast<unsigned char>(text[i])) != 0) {
            ++i;
        }
    };

    skip_ws();
    if (i >= text.size() || text[i] != '{') {
        return std::nullopt;
    }
    ++i;
    skip_ws();
    if (i < text.size() && text[i] == '}') {
        return object;
    }

    while (i < text.size()) {
        skip_ws();
        if (i >= text.size() || text[i] != '"') {
            return std::nullopt;
        }
        ++i;
        std::string key;
        while (i < text.size() && text[i] != '"') {
            key += text[i++];
        }
        if (i >= text.size()) {
            return std::nullopt;
        }
        ++i;
        skip_ws();
        if (i >= text.size() || text[i] != ':') {
            return std::nullopt;
        }
        ++i;
        skip_ws();
        std::string value;
        if (i < text.size() && text[i] == '"') {
            ++i;
            while (i < text.size() && text[i] != '"') {
                value += text[i++];
            }
            if (i >= text.size()) {
                return std::nullopt;
            }
            ++i;
        } else {
            while (i < text.size() && text[i] != ',' && text[i] != '}') {
                if (std::isspace(static_cast<unsigned char>(text[i])) == 0) {
                    value += text[i];
                }
                ++i;
            }
        }
        object[key] = value;
        skip_ws();
        if (i < text.size() && text[i] == ',') {
            ++i;
            continue;
        }
        if (i < text.size() && text[i] == '}') {
            return object;
        }
        return std::nullopt;
    }
    return std::nullopt;
}

std::optional<double> json_number_field(const std::map<std::string, std::string>& object, const std::string& key) {
    const auto it = object.find(key);
    if (it == object.end() || it->second.empty()) {
        return std::nullopt;
    }
    try {
        return std::stod(it->second);
    } catch (...) {
        return std::nullopt;
    }
}

std::optional<std::string> json_string_field(const std::map<std::string, std::string>& object, const std::string& key) {
    const auto it = object.find(key);
    if (it == object.end()) {
        return std::nullopt;
    }
    return it->second;
}

}  // namespace vtel
