/**
 * @file nmea.cpp
 * @author Mateusz Krajewski (matikrajek42@gmail.com)
 * @brief 
 * @version 0.1
 * @date 2024-12-19
 * 
 * @copyright Copyright (c) 2024
 * 
 */
#include "core/gps/nmea.hpp"
#include <vector>
#include <string>
#include <sstream>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <optional>
#include <algorithm>
#include <cctype>
#include <stdexcept>
namespace srp {
namespace core {

namespace {
    constexpr float knotsToKilometersPerHour = 1.852f;

    // "$<body>*HH": HH (2 hex digits, optionally followed by CR/LF) must equal the XOR of <body>.
    bool ChecksumValid(const std::string& s) {
        if (s.empty() || s[0] != '$') {
            return false;
        }
        const auto star = s.find('*');
        if (star == std::string::npos || star + 3 > s.size()) {
            return false;
        }
        if (!std::isxdigit(static_cast<unsigned char>(s[star + 1])) ||
            !std::isxdigit(static_cast<unsigned char>(s[star + 2]))) {
            return false;
        }
        for (size_t i = star + 3; i < s.size(); ++i) {
            if (s[i] != '\r' && s[i] != '\n') {
                return false;
            }
        }
        uint8_t x = 0;
        for (size_t i = 1; i < star; ++i) {
            x ^= static_cast<uint8_t>(s[i]);
        }
        const auto expected = static_cast<uint8_t>(std::stoul(s.substr(star + 1, 2), nullptr, 16));
        return x == expected;
    }

    // std::sto* parse the longest valid prefix ("5421.0#022" -> 5421.0), so require the whole field to be a
    // plain decimal number (throws std::invalid_argument otherwise; Parse maps it to nullopt).
    void RequireDecimal(const std::string& str, const bool allow_sign) {
        if (str.empty() || str.find_first_not_of(allow_sign ? "0123456789.+-" : "0123456789") != std::string::npos) {
            throw std::invalid_argument("not a decimal number");
        }
    }
    double ToDouble(const std::string& str) {
        RequireDecimal(str, true);
        size_t pos = 0;
        const double v = std::stod(str, &pos);
        if (pos != str.size()) {
            throw std::invalid_argument("trailing characters");
        }
        return v;
    }
    float ToFloat(const std::string& str) {
        RequireDecimal(str, true);
        size_t pos = 0;
        const float v = std::stof(str, &pos);
        if (pos != str.size()) {
            throw std::invalid_argument("trailing characters");
        }
        return v;
    }
    unsigned long ToUlong(const std::string& str) {  // NOLINT(runtime/int)
        RequireDecimal(str, false);
        size_t pos = 0;
        const auto v = std::stoul(str, &pos);
        if (pos != str.size()) {
            throw std::invalid_argument("trailing characters");
        }
        return v;
    }
}  // namespace

std::vector<std::string> Nmea::splitString(const std::string& str, const char& delimiter) {
    std::vector<std::string> result;
    std::stringstream ss(str);
    std::string token;
    while (std::getline(ss, token, delimiter)) {
        result.push_back(token);
    }
    return result;
}
std::optional<Nmea::NmeaType> Nmea::Parse(const std::string& gps_data) {
    try {
    if (!ChecksumValid(gps_data)) {
        return std::nullopt;
    }
    const auto start_p = gps_data.find(',');
    if (start_p == std::string::npos) {
        return std::nullopt;
    }
    const std::string seq_type = gps_data.substr(0, start_p);
    const std::string data_part = gps_data.substr(start_p + 1);
    auto res = splitString(data_part);

    if (seq_type == "$GNGGA") {
        if (res.size() != 14) {
            return std::nullopt;
        }
        GPS_DATA_T data;
        if (res[5] == "0") {
            return std::nullopt;
        }
        data.timestamp = ToDouble(res[0]);
        data.latitude = ToDouble(res[1]);
        data.latitude_dir = res[2][0];
        data.longitude = ToDouble(res[3]);
        data.longitude_dir = res[4][0];
        data.satellite_nr = ToUlong(res[6]);
        data.HDOP = ToFloat(res[7]);
        data.height = ToFloat(res[8]);
        return NmeaType{data};
    } else if (seq_type == "$GNRMC") {
        if (res.size() < 8) {
            return std::nullopt;
        }

        GPS_DATA_RMC_T data;
        if (res[1] == "V") {
            return std::nullopt;
        }

        data.timestamp = ToDouble(res[0]);
        data.latitude = ToDouble(res[2]);
        data.latitude_dir = res[3][0];
        data.longitude = ToDouble(res[4]);
        data.longitude_dir = res[5][0];
        data.speed = ToDouble(res[6]);
        data.angle = ToDouble(res[7]);
        return NmeaType{data};
    } else if (seq_type == "$GNVTG") {
        if (res.size() < 8) {
            return std::nullopt;
        }

        GPS_DATA_VTG_T data;
        if (res.size() > 8 && !res[8].empty() && res[8][0] != 'A' && res[8][0] != 'D') {
            return std::nullopt;
        }

        data.trueCourseOverGround = ToFloat(res[0]);
        data.relativeSpeed = ToFloat(res[6]);

        data.trueCourseOverGround *= knotsToKilometersPerHour;
        return NmeaType{data};
    }


    return std::nullopt;
    } catch (const std::exception& e) {
        return std::nullopt;
    }
}

}  // namespace core
}  // namespace srp
