/**
 * @file ntp_init_errors_test.cc
 * @brief NtpController / DiscoveryManager: init errors are reported to the caller
 *
 * @copyright Copyright (c) 2026
 *
 */
// Audit S-A6-13: NtpController::Init ignored the results of TimestampMaster::Init, DiscoveryManager::Init and the
// socket inits, started its threads anyway and always returned true; DiscoveryManager::Init silently returned on an
// invalid local IP without starting the neighbour cleanup. Now an invalid IP / failed offer fails Init, while a socket
// error (address not assigned yet at boot) leaves the node as a local time master without the NTP threads.

#include <arpa/inet.h>
#include <gtest/gtest.h>
#include <sys/socket.h>
#include <chrono>  // NOLINT
#include <memory>
#include <optional>
#include <string>
#include <thread>  // NOLINT
#include <vector>
// Pre-include the dependencies, so that the access override below hits only the controller, its sockets and
// the timestamp master (white-box check that no RX/NTP thread was started).
#include "ara/log/logging_menager.h"
#include "bindings/common/shm/shm_proxy.h"
#include "bindings/common/shm/shm_skeleton.h"
#include "communication-core/sockets/Isocket.h"
#include "core/timestamp/Itimestamp_driver.h"
#include "mw/timestamp_mw/ntp/config/config_manager.hpp"
#include "mw/timestamp_mw/ntp/discovery/discovery_manager.hpp"
#include "srp/mw/tinyNTP/ntpStruct.h"
#define private public  // NOLINT
#include "communication-core/sockets/udp_multicast_socket.h"
#include "communication-core/sockets/udp_socket.h"
#include "core/timestamp/timestamp_driver.hpp"
#include "mw/timestamp_mw/ntp/controller/ntp_controller.hpp"
#undef private

TEST(NtpInitErrorsTest, ControllerInitFailsOnUnusableIp) {
    srp::tinyNTP::NtpController controller;
    srp::tinyNTP::NtpConfig cfg{"not-an-ip", 3, 1000};
    EXPECT_FALSE(controller.Init(cfg));
    // the IP is validated before OfferService, so this failure is caused by the IP and not by the SHM offer
    EXPECT_EQ(controller.timestamp_.start, 0) << "local time offered before the IP was validated";
}

// 203.0.113.1 (TEST-NET-3) parses as an IP, but is not assigned to any local interface: the socket bind fails.
TEST(NtpInitErrorsTest, ControllerFallsBackToLocalTimeWhenSocketBindFails) {
    srp::tinyNTP::NtpController controller;
    srp::tinyNTP::NtpConfig cfg{"203.0.113.1", 3, 1000};
    EXPECT_TRUE(controller.Init(cfg)) << "a socket error must not fail the timestamp service";
    EXPECT_NE(controller.timestamp_.start, 0) << "local time base not offered";
    EXPECT_FALSE(controller.ntp_thread.joinable()) << "NTP sync thread started without sockets";
    EXPECT_EQ(controller.udp_sock_.rx_thread, nullptr) << "UDP RX thread started on a failed socket";
    EXPECT_EQ(controller.multicast_sock_.rx_thread, nullptr) << "multicast RX thread started on a failed socket";
    const auto t1 = controller.GetTimestamp();
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    EXPECT_GT(controller.GetTimestamp(), t1) << "local time does not advance";
}

TEST(NtpInitErrorsTest, DiscoveryInitRejectsInvalidIp) {
    srp::tinyNTP::DiscoveryManager dm;
    EXPECT_FALSE(dm.Init("not-an-ip", 7, false));
}

TEST(NtpInitErrorsTest, DiscoveryInitAcceptsValidIp) {
    srp::tinyNTP::DiscoveryManager dm;
    EXPECT_TRUE(dm.Init("192.168.10.51", 3, false));
}

TEST(NtpInitErrorsTest, NodeInfoDefaultsAreDefined) {
    const srp::tinyNTP::NodeInfo node{};
    EXPECT_EQ(node.ip_numeric, 0u);
    EXPECT_EQ(node.ntp_class, 7);
    EXPECT_TRUE(node.holdover);
}
