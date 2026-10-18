#pragma once

#include <cstdarg>

namespace Xylem {
inline constexpr const char* TAG = "Xylem";
}

enum class LogLevel {
    DEBUG,
    INFO,
    WARN,
    ERROR
};

class Logger {
public:
    void init(unsigned long baudRate);

    // proper public methods with some custom gcc attributes to make warnings/error cleaner

    // log as LogLevel::DEBUG
    void d(const char* tag, const char* fmt, ...)
        __attribute__((format(printf, 3, 4)));

    // log as LogLevel::INFO
    void i(const char* tag, const char* fmt, ...)
        __attribute__((format(printf, 3, 4)));

    // log as LogLevel::WARN
    void w(const char* tag, const char* fmt, ...)
        __attribute__((format(printf, 3, 4)));

    // log as LogLevel::ERROR
    void e(const char* tag, const char* fmt, ...)
        __attribute__((format(printf, 3, 4)));

private:
    void log(LogLevel level, const char* tag, const char* fmt, va_list args);
};

extern Logger logger;
