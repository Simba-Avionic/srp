/**
 * @file test_event_data_computer_temp.cc
 * @brief (S-A1-01) EventData::SetComputerTemp stores readings under the sensor index
 *
 * @copyright Copyright (c) 2026
 *
 */
#include "gtest/gtest.h"
#include "apps/ec/radio_service/event_data.h"

namespace srp {
namespace apps {
namespace radio {

// S-A1-01: SomeIPController calls SetComputerTemp(board, <sensor 0|1|2>, res.Value()),
// i.e. (board, index, temp). With the former (board, temp, index) signature a real reading
// landed in `index`, was dropped by the `index >= 3` guard and temps[] stayed 0.
TEST(EventDataComputerTemp, EbTempReadingIsStoredUnderSensorIndex) {
  auto ed = EventData::GetInstance();
  ed->SetComputerTemp(BoardType_e::EB, 0, 35);
  ed->SetComputerTemp(BoardType_e::EB, 1, 40);
  ed->SetComputerTemp(BoardType_e::EB, 2, 25);
  const auto t = ed->GetComputerTelemetry(BoardType_e::EB);
  EXPECT_EQ(t.temps[0], 35);
  EXPECT_EQ(t.temps[1], 40);
  EXPECT_EQ(t.temps[2], 25);
}

TEST(EventDataComputerTemp, MbTempReadingIsStoredUnderSensorIndex) {
  auto ed = EventData::GetInstance();
  ed->SetComputerTemp(BoardType_e::MB, 0, 35);
  ed->SetComputerTemp(BoardType_e::MB, 1, 40);
  ed->SetComputerTemp(BoardType_e::MB, 2, 25);
  const auto t = ed->GetComputerTelemetry(BoardType_e::MB);
  EXPECT_EQ(t.temps[0], 35);
  EXPECT_EQ(t.temps[1], 40);
  EXPECT_EQ(t.temps[2], 25);
}

TEST(EventDataComputerTemp, BoardsAreIndependent) {
  auto ed = EventData::GetInstance();
  ed->SetComputerTemp(BoardType_e::EB, 1, 50);
  ed->SetComputerTemp(BoardType_e::MB, 1, 60);
  EXPECT_EQ(ed->GetComputerTelemetry(BoardType_e::EB).temps[1], 50);
  EXPECT_EQ(ed->GetComputerTelemetry(BoardType_e::MB).temps[1], 60);
}

TEST(EventDataComputerTemp, ReadingOutsideUint8RangeIsSaturated) {
  auto ed = EventData::GetInstance();
  ed->SetComputerTemp(BoardType_e::EB, 0, -20);
  ed->SetComputerTemp(BoardType_e::EB, 1, 300);
  ed->SetComputerTemp(BoardType_e::EB, 2, 255);
  const auto t = ed->GetComputerTelemetry(BoardType_e::EB);
  EXPECT_EQ(t.temps[0], 0);
  EXPECT_EQ(t.temps[1], 255);
  EXPECT_EQ(t.temps[2], 255);
}

TEST(EventDataComputerTemp, SensorIndexOutOfRangeIsIgnored) {
  auto ed = EventData::GetInstance();
  ed->SetComputerTemp(BoardType_e::MB, 2, 30);
  ed->SetComputerTemp(BoardType_e::MB, 3, 99);
  ed->SetComputerTemp(BoardType_e::MB, 255, 99);
  const auto t = ed->GetComputerTelemetry(BoardType_e::MB);
  EXPECT_EQ(t.temps[2], 30);
}

}  // namespace radio
}  // namespace apps
}  // namespace srp
