#include "config.h"
#include "logger.h"
#include "rest_server.h"
#include <iostream>
#include <signal.h>
#include <thread>
#include <chrono>

static vtkpp::RESTServer* g_server = nullptr;

void signalHandler(int signal) {
    std::cout << "\nReceived signal " << signal << ", shutting down..." << std::endl;
    if (g_server) {
        g_server->stop();
    }
}

void printUsage(const char* programName) {
    std::cout << "Usage: " << programName << " [options]\n"
              << "Options:\n"
              << "  -c, --config <file>   Path to config file\n"
              << "  -p, --port <port>     Server port (default: 8080)\n"
              << "  -b, --bind <addr>     Bind address (default: 0.0.0.0)\n"
              << "  -d, --data <dir>      Data directory\n"
              << "  -l, --log-level <level> Log level (TRACE, DEBUG, INFO, WARN, ERROR)\n"
              << "  -h, --help            Show this help message\n"
              << std::endl;
}

int main(int argc, char* argv[]) {
    std::string configFile;
    uint16_t port = 0;
    std::string bindAddress;
    std::string dataDir;
    std::string logLevel;

    for (int i = 1; i < argc; i++) {
        std::string arg = argv[i];
        if (arg == "-h" || arg == "--help") {
            printUsage(argv[0]);
            return 0;
        } else if (arg == "-c" || arg == "--config") {
            if (i + 1 < argc) {
                configFile = argv[++i];
            }
        } else if (arg == "-p" || arg == "--port") {
            if (i + 1 < argc) {
                port = static_cast<uint16_t>(std::stoi(argv[++i]));
            }
        } else if (arg == "-b" || arg == "--bind") {
            if (i + 1 < argc) {
                bindAddress = argv[++i];
            }
        } else if (arg == "-d" || arg == "--data") {
            if (i + 1 < argc) {
                dataDir = argv[++i];
            }
        } else if (arg == "-l" || arg == "--log-level") {
            if (i + 1 < argc) {
                logLevel = argv[++i];
            }
        }
    }

    vtkpp::Config& config = vtkpp::Config::instance();

    if (!configFile.empty()) {
        if (!config.loadFromFile(configFile)) {
            std::cerr << "Warning: Could not load config file: " << configFile << std::endl;
        }
    }

    config.loadFromEnv();

    if (port > 0) config.setPort(port);
    if (!bindAddress.empty()) config.setBindAddress(bindAddress);
    if (!dataDir.empty()) config.setDataDirectory(dataDir);
    if (!logLevel.empty()) config.setLogLevel(logLevel);

    vtkpp::Logger::instance().init(config.getLogLevel(), config.getLogFile());

    LOG_INFO << "Starting VTK Post-Processor Service...";
    LOG_INFO << "Version: 1.0.0";
    LOG_INFO << "Bind address: " << config.getBindAddress();
    LOG_INFO << "Port: " << config.getPort();
    LOG_INFO << "Worker threads: " << config.getWorkerThreads();
    LOG_INFO << "Data directory: " << config.getDataDirectory();
    LOG_INFO << "Cache size: " << config.getCacheSizeMB() << " MB";
    LOG_INFO << "Default pressure field: " << config.getDefaultPressureField();

    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);

    vtkpp::RESTServer server;
    g_server = &server;

    if (!server.start(config.getBindAddress(), config.getPort(), config.getWorkerThreads())) {
        LOG_ERROR << "Failed to start server";
        return 1;
    }

    LOG_INFO << "Server started successfully!";
    LOG_INFO << "Available endpoints:";
    LOG_INFO << "  GET  /health                  - Health check";
    LOG_INFO << "  GET  /api/info                - Server info";
    LOG_INFO << "  GET  /api/datasets            - List loaded datasets";
    LOG_INFO << "  POST /api/datasets            - Load dataset";
    LOG_INFO << "  POST /api/query/point         - Query single point";
    LOG_INFO << "  POST /api/query/batch         - Batch query multiple points";

    while (server.isRunning()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }

    LOG_INFO << "Server shutdown complete";
    return 0;
}
