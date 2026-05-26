#pragma once

#include <string>
#include <sstream>
#include <memory>
#include <mutex>
#include <fstream>
#include <chrono>
#include <iostream>

namespace vtkpp {

enum class LogLevel {
    TRACE,
    DEBUG,
    INFO,
    WARN,
    ERROR,
    FATAL
};

class Logger {
public:
    static Logger& instance();

    void init(const std::string& level, const std::string& filename = "");

    void log(LogLevel level, const std::string& message);

    void setLevel(LogLevel level) { currentLevel_ = level; }
    LogLevel getLevel() const { return currentLevel_; }

    bool isLevelEnabled(LogLevel level) const {
        return static_cast<int>(level) >= static_cast<int>(currentLevel_);
    }

    static std::string levelToString(LogLevel level);
    static LogLevel stringToLevel(const std::string& str);

private:
    Logger();
    ~Logger();
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    std::string formatMessage(LogLevel level, const std::string& message);

    LogLevel currentLevel_;
    std::ofstream fileStream_;
    std::mutex mutex_;
    bool consoleOutput_;
};

class LogStream {
public:
    LogStream(LogLevel level) : level_(level), enabled_(Logger::instance().isLevelEnabled(level)) {}
    
    ~LogStream() {
        if (enabled_) {
            Logger::instance().log(level_, stream_.str());
        }
    }

    template<typename T>
    LogStream& operator<<(const T& value) {
        if (enabled_) {
            stream_ << value;
        }
        return *this;
    }

private:
    LogLevel level_;
    bool enabled_;
    std::ostringstream stream_;
};

#define LOG_TRACE vtkpp::LogStream(vtkpp::LogLevel::TRACE)
#define LOG_DEBUG vtkpp::LogStream(vtkpp::LogLevel::DEBUG)
#define LOG_INFO vtkpp::LogStream(vtkpp::LogLevel::INFO)
#define LOG_WARN vtkpp::LogStream(vtkpp::LogLevel::WARN)
#define LOG_ERROR vtkpp::LogStream(vtkpp::LogLevel::ERROR)
#define LOG_FATAL vtkpp::LogStream(vtkpp::LogLevel::FATAL)

}
