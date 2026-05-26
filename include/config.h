#pragma once

#include <string>
#include <cstdint>

namespace vtkpp {

class Config {
public:
    static Config& instance();

    bool loadFromFile(const std::string& filepath);
    bool loadFromEnv();

    uint16_t getPort() const { return port_; }
    const std::string& getBindAddress() const { return bindAddress_; }
    size_t getWorkerThreads() const { return workerThreads_; }
    const std::string& getDataDirectory() const { return dataDirectory_; }
    size_t getCacheSizeMB() const { return cacheSizeMB_; }
    size_t getChunkSizeKB() const { return chunkSizeKB_; }
    const std::string& getLogLevel() const { return logLevel_; }
    const std::string& getLogFile() const { return logFile_; }
    size_t getMaxRequestSizeMB() const { return maxRequestSizeMB_; }
    bool getEnableCors() const { return enableCors_; }
    const std::string& getDefaultPressureField() const { return defaultPressureField_; }
    size_t getSpatialIndexMaxDepth() const { return spatialIndexMaxDepth_; }
    size_t getSpatialIndexMaxPoints() const { return spatialIndexMaxPoints_; }

    void setPort(uint16_t port) { port_ = port; }
    void setBindAddress(const std::string& addr) { bindAddress_ = addr; }
    void setWorkerThreads(size_t n) { workerThreads_ = n; }
    void setDataDirectory(const std::string& dir) { dataDirectory_ = dir; }
    void setCacheSizeMB(size_t mb) { cacheSizeMB_ = mb; }
    void setChunkSizeKB(size_t kb) { chunkSizeKB_ = kb; }
    void setLogLevel(const std::string& level) { logLevel_ = level; }
    void setLogFile(const std::string& file) { logFile_ = file; }
    void setEnableCors(bool enable) { enableCors_ = enable; }
    void setDefaultPressureField(const std::string& field) { defaultPressureField_ = field; }

private:
    Config();
    ~Config() = default;
    Config(const Config&) = delete;
    Config& operator=(const Config&) = delete;

    uint16_t port_;
    std::string bindAddress_;
    size_t workerThreads_;
    std::string dataDirectory_;
    size_t cacheSizeMB_;
    size_t chunkSizeKB_;
    std::string logLevel_;
    std::string logFile_;
    size_t maxRequestSizeMB_;
    bool enableCors_;
    std::string defaultPressureField_;
    size_t spatialIndexMaxDepth_;
    size_t spatialIndexMaxPoints_;
};

}
