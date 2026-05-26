#include "config.h"
#include <fstream>
#include <sstream>
#include <cstdlib>
#include <algorithm>
#include <cctype>

namespace vtkpp {

Config::Config()
    : port_(8080)
    , bindAddress_("0.0.0.0")
    , workerThreads_(4)
    , dataDirectory_("./data")
    , cacheSizeMB_(1024)
    , chunkSizeKB_(64)
    , logLevel_("INFO")
    , logFile_("")
    , maxRequestSizeMB_(10)
    , enableCors_(true)
    , defaultPressureField_("Pressure")
    , spatialIndexMaxDepth_(12)
    , spatialIndexMaxPoints_(100)
{}

Config& Config::instance() {
    static Config inst;
    return inst;
}

static std::string trim(const std::string& s) {
    auto start = s.begin();
    while (start != s.end() && std::isspace(*start)) {
        start++;
    }
    auto end = s.end();
    do {
        end--;
    } while (std::distance(start, end) > 0 && std::isspace(*end));
    return std::string(start, end + 1);
}

bool Config::loadFromFile(const std::string& filepath) {
    std::ifstream file(filepath);
    if (!file.is_open()) {
        return false;
    }

    std::string line;
    while (std::getline(file, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') {
            continue;
        }

        size_t eqPos = line.find('=');
        if (eqPos == std::string::npos) {
            continue;
        }

        std::string key = trim(line.substr(0, eqPos));
        std::string value = trim(line.substr(eqPos + 1));

        if (key == "port") {
            port_ = static_cast<uint16_t>(std::stoi(value));
        } else if (key == "bind_address") {
            bindAddress_ = value;
        } else if (key == "worker_threads") {
            workerThreads_ = static_cast<size_t>(std::stoi(value));
        } else if (key == "data_directory") {
            dataDirectory_ = value;
        } else if (key == "cache_size_mb") {
            cacheSizeMB_ = static_cast<size_t>(std::stoi(value));
        } else if (key == "chunk_size_kb") {
            chunkSizeKB_ = static_cast<size_t>(std::stoi(value));
        } else if (key == "log_level") {
            logLevel_ = value;
        } else if (key == "log_file") {
            logFile_ = value;
        } else if (key == "max_request_size_mb") {
            maxRequestSizeMB_ = static_cast<size_t>(std::stoi(value));
        } else if (key == "enable_cors") {
            enableCors_ = (value == "true" || value == "1" || value == "yes");
        } else if (key == "default_pressure_field") {
            defaultPressureField_ = value;
        } else if (key == "spatial_index_max_depth") {
            spatialIndexMaxDepth_ = static_cast<size_t>(std::stoi(value));
        } else if (key == "spatial_index_max_points") {
            spatialIndexMaxPoints_ = static_cast<size_t>(std::stoi(value));
        }
    }

    return true;
}

bool Config::loadFromEnv() {
    const char* envPort = std::getenv("VTKPP_PORT");
    if (envPort) {
        port_ = static_cast<uint16_t>(std::stoi(envPort));
    }

    const char* envBind = std::getenv("VTKPP_BIND_ADDRESS");
    if (envBind) {
        bindAddress_ = envBind;
    }

    const char* envWorkers = std::getenv("VTKPP_WORKER_THREADS");
    if (envWorkers) {
        workerThreads_ = static_cast<size_t>(std::stoi(envWorkers));
    }

    const char* envDataDir = std::getenv("VTKPP_DATA_DIRECTORY");
    if (envDataDir) {
        dataDirectory_ = envDataDir;
    }

    const char* envCache = std::getenv("VTKPP_CACHE_SIZE_MB");
    if (envCache) {
        cacheSizeMB_ = static_cast<size_t>(std::stoi(envCache));
    }

    const char* envLogLevel = std::getenv("VTKPP_LOG_LEVEL");
    if (envLogLevel) {
        logLevel_ = envLogLevel;
    }

    const char* envLogFile = std::getenv("VTKPP_LOG_FILE");
    if (envLogFile) {
        logFile_ = envLogFile;
    }

    const char* envCors = std::getenv("VTKPP_ENABLE_CORS");
    if (envCors) {
        std::string val(envCors);
        enableCors_ = (val == "true" || val == "1" || val == "yes");
    }

    const char* envField = std::getenv("VTKPP_DEFAULT_PRESSURE_FIELD");
    if (envField) {
        defaultPressureField_ = envField;
    }

    return true;
}

}
