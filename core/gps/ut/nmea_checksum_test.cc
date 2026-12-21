/**
 * @file nmea_checksum_test.cc
 * @brief NMEA: checksum verification and strict numeric fields (audit S-A7-08).
 *
 * @copyright Copyright (c) 2024
 */
#include <gtest/gtest.h>

#include <cstdint>
#include <cstdio>
#include <string>

#include "core/gps/nmea.hpp"

namespace {
// Builds "$<body>*HH" with the correct XOR checksum.
std::string WithChecksum(const std::string& body) {
  uint8_t x = 0;
  for (char c : body) {
    x ^= static_cast<uint8_t>(c);
  }
  char buf[8];
  std::snprintf(buf, sizeof(buf), "*%02X", x);
  return "$" + body + buf;
}
const char kGga[] = "GNGGA,182658.40,5421.08022,N,01835.23691,E,1,08,2.00,120.5,M,32.8,M,,";
const char kRmc[] = "GNRMC,182658.40,A,5421.08022,N,01835.23691,E,0.5,12.3,191224,,,A";
const char kVtg[] = "GNVTG,12.3,T,,M,0.5,N,0.9,K,A";

std::string WithWrongChecksum(const std::string& body) {
  const std::string good = WithChecksum(body);
  const std::string hh = good.substr(good.size() - 2);
  return good.substr(0, good.size() - 2) + (hh == "00" ? "01" : "00");
}
}  // namespace

// S-A7-08: a frame with a wrong checksum used to be accepted.
TEST(NmeaChecksum, WrongChecksumIsRejected) {
  // Control: correct checksum is accepted.
  ASSERT_TRUE(srp::core::Nmea::Parse(WithChecksum(kGga)).has_value());
  EXPECT_FALSE(srp::core::Nmea::Parse(WithWrongChecksum(kGga)).has_value());
  EXPECT_FALSE(srp::core::Nmea::Parse(WithWrongChecksum(kRmc)).has_value());
  EXPECT_FALSE(srp::core::Nmea::Parse(WithWrongChecksum(kVtg)).has_value());
}

TEST(NmeaChecksum, ValidChecksumAcceptedForAllSentences) {
  EXPECT_TRUE(srp::core::Nmea::Parse(WithChecksum(kGga)).has_value());
  EXPECT_TRUE(srp::core::Nmea::Parse(WithChecksum(kRmc)).has_value());
  EXPECT_TRUE(srp::core::Nmea::Parse(WithChecksum(kVtg)).has_value());
  // trailing CR/LF is fine
  EXPECT_TRUE(srp::core::Nmea::Parse(WithChecksum(kGga) + "\r\n").has_value());
}

TEST(NmeaChecksum, MissingOrMalformedChecksumIsRejected) {
  const std::string good = WithChecksum(kGga);
  EXPECT_FALSE(srp::core::Nmea::Parse(good.substr(0, good.size() - 3)).has_value());  // no "*hh"
  EXPECT_FALSE(srp::core::Nmea::Parse(good.substr(0, good.size() - 1)).has_value());  // one digit
  EXPECT_FALSE(srp::core::Nmea::Parse(good.substr(0, good.size() - 2) + "ZZ").has_value());
  EXPECT_FALSE(srp::core::Nmea::Parse(good + "X").has_value());  // garbage after the checksum
}

// S-A7-08: std::stod parsed a prefix ("5421.0#022" -> 5421.0), so a corrupted numeric field was accepted even
// when the checksum was valid.
TEST(NmeaChecksum, CorruptedNumericFieldIsRejected) {
  EXPECT_FALSE(srp::core::Nmea::Parse(
      WithChecksum("GNRMC,182658.40,A,5421.0#022,N,01835.23691,E,0.5,12.3,191224,,,A")).has_value());
  EXPECT_FALSE(srp::core::Nmea::Parse(
      WithChecksum("GNGGA,182658.40,5421.08022,N,01835.23691,E,1,8x,2.00,120.5,M,32.8,M,,")).has_value());
  EXPECT_FALSE(srp::core::Nmea::Parse(
      WithChecksum("GNGGA,182658.40,5421.08022,N,01835.23691,E,1,08,2.00,12o.5,M,32.8,M,,")).has_value());
  EXPECT_FALSE(srp::core::Nmea::Parse(
      WithChecksum("GNGGA,182658.40,5421.08022,N,01835.23691,E,1,-1,2.00,120.5,M,32.8,M,,")).has_value());
  EXPECT_FALSE(srp::core::Nmea::Parse(
      WithChecksum("GNVTG,12.3abc,T,,M,0.5,N,0.9,K,A")).has_value());
}
