/**
 * @file log_filename_test.cc
 * @brief Log file name is portable and never reuses an existing log (S-A2-03)
 *
 * @copyright Copyright (c) 2026
 *
 */
#include <gtest/gtest.h>

#include <filesystem>  // NOLINT
#include <fstream>
#include <iterator>
#include <set>
#include <string>

#include "apps/ec/logger_service/service/log_filename.hpp"

namespace srp {
namespace logger {
namespace {

const core::time::Date_t kDate{2026, 12, 3, 9, 5, 7};

std::function<bool(const std::string&)> NoneExists() {
  return [](const std::string&) { return false; };
}

TEST(LogFilename, UsesFullDateWithoutPortabilityHazards) {
  const auto name = MakeLogFilename("/home/root/", kDate, NoneExists());
  ASSERT_TRUE(name.has_value());
  EXPECT_EQ(*name, "/home/root/20261203_090507_log.csv");
  EXPECT_EQ(name->find(':'), std::string::npos);
}

TEST(LogFilename, DiffersForSameDayAndTimeInAnotherMonthOrYear) {
  std::set<std::string> names;
  for (const auto& d : {core::time::Date_t{2026, 11, 3, 9, 5, 7}, core::time::Date_t{2026, 12, 3, 9, 5, 7},
                        core::time::Date_t{2027, 12, 3, 9, 5, 7}}) {
    names.insert(*MakeLogFilename("/d/", d, NoneExists()));
  }
  EXPECT_EQ(names.size(), 3u);
}

TEST(LogFilename, AddsSuffixWhenFileExists) {
  std::set<std::string> taken{"/d/20261203_090507_log.csv", "/d/20261203_090507_1_log.csv"};
  const auto name = MakeLogFilename("/d/", kDate, [&](const std::string& p) { return taken.count(p) > 0; });
  ASSERT_TRUE(name.has_value());
  EXPECT_EQ(*name, "/d/20261203_090507_2_log.csv");
}

TEST(LogFilename, MissingTimeGivesUnknownTimeNameAndStillAvoidsCollision) {
  std::set<std::string> taken{"/d/unknown_time_log.csv"};
  const auto name = MakeLogFilename("/d/", std::nullopt, [&](const std::string& p) { return taken.count(p) > 0; });
  ASSERT_TRUE(name.has_value());
  EXPECT_EQ(*name, "/d/unknown_time_1_log.csv");
}

TEST(LogFilename, GivesUpInsteadOfReusingAnExistingFile) {
  const auto name = MakeLogFilename("/d/", kDate, [](const std::string&) { return true; });
  EXPECT_FALSE(name.has_value());
}

// S-A2-03: restart within the same second used to reuse the path and truncate the previous log.
TEST(LogFilename, SecondSessionInTheSameSecondKeepsFirstLog) {
  const auto dir = std::filesystem::temp_directory_path() / "srp_log_filename_test";
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  const std::string prefix = dir.string() + "/";
  const auto exists = [](const std::string& p) { return std::filesystem::exists(p); };

  const auto first = MakeLogFilename(prefix, kDate, exists);
  ASSERT_TRUE(first.has_value());
  { std::ofstream(*first) << "session 1\n"; }

  const auto second = MakeLogFilename(prefix, kDate, exists);
  ASSERT_TRUE(second.has_value());
  EXPECT_NE(*first, *second);
  { std::ofstream(*second) << "session 2\n"; }

  std::ifstream in(*first);
  const std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  EXPECT_EQ(content, "session 1\n");
  std::filesystem::remove_all(dir);
}

}  // namespace
}  // namespace logger
}  // namespace srp
