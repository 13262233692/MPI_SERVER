#include "logger.h"
#include <iomanip>
#include <ctime>

namespace vtkpp {

Logger::Logger()
    : currentLevel_(LogLevel::INFO)
    , consoleOutput_(true)
{}

Logger::~Logger() {
    if (fileStream_.is_open()) {
        fileStream_.close();
    }
}

Logger& Logger::instance() {
    static Logger inst;
    return inst;
}

void Logger::init(const std::string& level, const std::string& filename) {
    currentLevel_ = stringToLevel(level);

    if (!filename.empty()) {
        fileStream_.open(filename, std::ios::app);
        if (!fileStream_.is_open()) {
            std::cerr << "Failed to open log file: " << filename << std::endl;
        }
    }
}

std::string Logger::levelToString(LogLevel level) {
    switch (level) {
        case LogLevel::TRACE: return "TRACE";
        case LogLevel::DEBUG: return "DEBUG";
        case LogLevel::INFO:  return "INFO ";
        case LogLevel::WARN:  return "WARN ";
        case LogLevel::ERROR: return "ERROR";
        case LogLevel::FATAL: return "FATAL";
        default: return "UNKNOWN";
    }
}

LogLevel Logger::stringToLevel(const std::string& str) {
    std::string upper = str;
    for (char& c : upper) {
        c = std::toupper(c);
    }

    if (upper == "TRACE") return LogLevel::TRACE;
    if (upper == "DEBUG") return LogLevel::DEBUG;
    if (upper == "INFO")  return LogLevel::INFO;
    if (upper == "WARN" || upper == "WARNING") return LogLevel::WARN;
    if (upper == "ERROR") return LogLevel::ERROR;
    if (upper == "FATAL") return LogLevel::FATAL;
    return LogLevel::INFO;
}

std::string Logger::formatMessage(LogLevel level, const std::string& message) {
    auto now = std::chrono::system_clock::now();
    std::time_t nowTime = std::chrono::system_clock::to_time_t(now);
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        now.time_since_epoch()) % 1000;

    std::ostringstream oss;
    oss << std::put_time(std::localtime(&nowTime), "%Y-%m-%d %H:%M:%S");
    oss << '.' << std::setfill('0') << std::setw(3) << ms.count();
    oss << " [" << levelToString(level) << "] " << message;
    return oss.str();
}

void Logger::log(LogLevel level, const std::string& message) {
    if (static_cast<int>(level) < static_cast<int>(currentLevel_)) {
        return;
    }

    std::string formatted = formatMessage(level, message);

    std::lock_guard<std::mutex> lock(mutex_);

    if (consoleOutput_) {
        if (level >= LogLevel::ERROR) {
            std::cerr << formatted << std::endl;
        } else {
            std::cout << formatted << std::endl;
        }
    }

    if (fileStream_.is_open()) {
        fileStream_ << formatted << std::endl;
        fileStream_.flush();
    }
}

}
