#include <Arduino.h>
#include <Xylem.h>

// hide internal levelName()
namespace {

const char* levelName(LogLevel level) {
    switch (level) {
        case LogLevel::DEBUG:
            return "DEBUG";
        case LogLevel::INFO:
            return "INFO";
        case LogLevel::WARN:
            return "WARN";
        case LogLevel::ERROR:
            return "ERROR";
    }

    return "?"; // SHOULD not happen
}

}

Logger logger;

void Logger::init(unsigned long baudRate) {
    Serial.begin(baudRate);
    i(Xylem::TAG, "Logger init done at %lu baud", baudRate);
}

void Logger::log(LogLevel level, const char* tag, const char* fmt, va_list args) {
    // try formatting into stack buffer
    char stackBuffer[128];
    va_list probe;
    va_copy(probe, args);
    int needed = vsnprintf(stackBuffer, sizeof(stackBuffer), fmt, probe);
    va_end(probe);

    if (needed < 0) {
        return;  // formatting error
    }

    char* message = stackBuffer;
    if (static_cast<size_t>(needed) >= sizeof(stackBuffer)) {
        // reformat into heap buffer if we didn't succeed
        char* heapMessage = new (std::nothrow) char[static_cast<size_t>(needed) + 1];
        if (heapMessage) {
            vsnprintf(heapMessage, static_cast<size_t>(needed) + 1, fmt, args);
            message = heapMessage;
        }
    }

    Serial.printf("[%s][%s] %lu: %s\r\n", levelName(level), tag, millis(), message);

    if (message != stackBuffer) {
        delete[] message;
    }
}

void Logger::d(const char* tag, const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    log(LogLevel::DEBUG, tag, fmt, args);
    va_end(args);
}

void Logger::i(const char* tag, const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    log(LogLevel::INFO, tag, fmt, args);
    va_end(args);
}

void Logger::w(const char* tag, const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    log(LogLevel::WARN, tag, fmt, args);
    va_end(args);
}

void Logger::e(const char* tag, const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    log(LogLevel::ERROR, tag, fmt, args);
    va_end(args);
}
