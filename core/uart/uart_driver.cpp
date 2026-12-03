/**
 * @file uart_driver.cpp
 * @author Mateusz Krajewski (matikrajek42@gmail.com)
 * @brief
 * @version 0.1
 * @date 2024-12-19
 *
 * @copyright Copyright (c) 2024
 *
 */

#include <fcntl.h>
#include <poll.h>
#include <sys/eventfd.h>
#include <unistd.h>
#include <termios.h>
#include <errno.h>
#include <chrono>  // NOLINT
#include <stop_token>  // NOLINT
#include <string>
#include <vector>
#include <cstring>
#include <cstdint>
#include <optional>
#include "core/uart/uart_driver.hpp"
namespace srp {
namespace core {
namespace uart {

namespace {
// Blocks until the deadline passes or efd becomes readable (stop request); polls efd only.
void WaitUntilStopOrDeadline(const int efd, const std::chrono::steady_clock::time_point deadline) {
    while (true) {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now()).count();
        if (left <= 0) {
            return;
        }
        struct pollfd pfd;
        pfd.fd = efd;
        pfd.events = POLLIN;
        pfd.revents = 0;
        const int ret = poll(&pfd, 1, static_cast<int>(left));
        if (ret > 0 || (ret < 0 && errno != EINTR)) {
            return;
        }
    }
}
}  // namespace

UartDriver::UartDriver():
    serial_port(-1),
    logger_(ara::log::LoggingMenager::GetInstance()->CreateLogger(
        "uart", "", ara::log::LogLevel::kWarn)) {}

core::ErrorCode UartDriver::Write(const std::vector<uint8_t>& data) {
    auto n = write(serial_port, data.data(), data.size());
    if (n < 0) {
        return core::ErrorCode::kConnectionError;
    }
    if (static_cast<size_t>(n) != data.size()) {
        return core::ErrorCode::kError;
    }
    return core::ErrorCode::kOk;
}

/**
 * @brief Open UART port with the legacy (canonical) configuration
 *
 * @param portName
 * @param baudrate termios constant (B9600, B115200, ...)
 * @param timeout  ignored as before (VTIME is fixed by UartConfig::Legacy())
 * @return true
 * @return false
 */
bool UartDriver::Open(const std::string& portName, const uint32_t& baudrate, const uint8_t /*timeout*/) {
    return Open(portName, UartConfig::Legacy(baudrate));
}

/**
 * @brief Open UART port with an explicit configuration (see uart_config.hpp for the presets)
 */
bool UartDriver::Open(const std::string& portName, const UartConfig& config) {
    if (config.baudrate == B0) {  // B0 = hang up; also what GetBaudrateConstant() returns for an unsupported speed
        logger_.LogError() << "UartDriver::Open: unsupported baudrate (B0) for " << portName;
        return false;
    }
    Close();
    serial_port = open(portName.c_str(), O_RDWR | O_NOCTTY);
    if (serial_port == -1) {
        return false;
    }
    config_ = config;
    struct termios tty;
    if (tcgetattr(serial_port, &tty) != 0) {
        Close();
        return false;
    }
    config.ApplyTo(&tty);
    const int rc = tcsetattr(serial_port, TCSANOW, &tty);
    if (config.fail_on_apply_error && rc != 0) {
        Close();
        return false;
    }
    return true;
}

bool UartDriver::WaitForData(std::chrono::milliseconds timeout, const std::stop_token& stoken) {
    if (stoken.stop_requested()) {
        return false;
    }
    // eventfd budzony przez stop_callback (per wywolanie, zamykany przed wyjsciem - bez wycieku fd)
    const int efd = eventfd(0, EFD_CLOEXEC);
    if (efd < 0) {
        return false;
    }
    bool has_data = false;
    {
        const std::stop_callback wake{stoken, [efd]() {
            const uint64_t one = 1;
            const ssize_t unused = write(efd, &one, sizeof(one));
            static_cast<void>(unused);
        }};
        const auto deadline = std::chrono::steady_clock::now() + timeout;
        while (true) {
            const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
                deadline - std::chrono::steady_clock::now()).count();
            if (left < 0) {
                break;
            }
            struct pollfd fds[2];
            fds[0].fd = serial_port;
            fds[0].events = POLLIN;
            fds[0].revents = 0;
            fds[1].fd = efd;
            fds[1].events = POLLIN;
            fds[1].revents = 0;
            const int ret = poll(fds, 2, static_cast<int>(left));
            if (ret < 0 && errno == EINTR) {
                continue;
            }
            if (ret == 0 || (ret > 0 && (fds[1].revents & POLLIN))) {
                break;  // timeout albo stop
            }
            const bool port_failed = ret < 0 ||
                (fds[0].revents & (POLLERR | POLLHUP | POLLNVAL)) != 0;
            if (port_failed) {
                // S-A7-13: poll() reports POLLERR/POLLHUP/POLLNVAL (or fails) at once and for as long as the port
                // is broken, so returning immediately made the caller spin. Report "no data" only after the
                // rest of the timeout (a stop request still wakes us up).
                WaitUntilStopOrDeadline(efd, deadline);
                break;
            }
            has_data = (fds[0].revents & POLLIN) != 0;
            break;
        }
    }
    close(efd);
    return has_data && !stoken.stop_requested();
}

std::optional<std::vector<uint8_t>> UartDriver::Read(const uint16_t size) {
    const size_t bytes_to_read = (size == 0) ? config_.default_read_size : size;
    std::vector<uint8_t> res(bytes_to_read);
    const ssize_t n = read(serial_port, res.data(), res.size());
    if (n > 0) {
        res.resize(n);
        return res;
    }
    return std::nullopt;
}
void UartDriver::Close() {
    if (serial_port < 0) {
        return;  // not open or already closed
    }
    close(serial_port);
    serial_port = -1;
}

UartDriver::~UartDriver() {
    Close();
}

}  // namespace uart
}  // namespace core
}  // namespace srp
