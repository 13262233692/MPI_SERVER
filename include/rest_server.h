#pragma once

#include "common.h"
#include "interpolator.h"
#include <string>
#include <vector>
#include <unordered_map>
#include <functional>
#include <memory>
#include <thread>
#include <mutex>

namespace vtkpp {

class HTTPServer {
public:
    struct Request {
        std::string method;
        std::string path;
        std::unordered_map<std::string, std::string> headers;
        std::unordered_map<std::string, std::string> queryParams;
        std::string body;
    };

    struct Response {
        int statusCode;
        std::unordered_map<std::string, std::string> headers;
        std::string body;

        Response() : statusCode(200) {}
        Response(int code) : statusCode(code) {}
        Response(int code, const std::string& body) : statusCode(code), body(body) {}

        void setJSON(const std::string& json) {
            body = json;
            headers["Content-Type"] = "application/json";
        }

        void setText(const std::string& text) {
            body = text;
            headers["Content-Type"] = "text/plain";
        }
    };

    using HandlerFunc = std::function<Response(const Request&)>;

    HTTPServer();
    ~HTTPServer();

    void addRoute(const std::string& method, const std::string& path, HandlerFunc handler);

    bool start(const std::string& address, uint16_t port, size_t numThreads = 4);

    void stop();

    bool isRunning() const { return running_; }

    void setCorsEnabled(bool enabled) { corsEnabled_ = enabled; }
    bool isCorsEnabled() const { return corsEnabled_; }

private:
    void serverLoop();
    void workerThread();
    Response handleRequest(const Request& request);
    Response handleOptions(const Request& request);

    bool parseRequest(const std::string& raw, Request& request);
    std::string serializeResponse(const Response& response);

    int serverSocket_;
    std::string address_;
    uint16_t port_;
    bool running_;
    size_t numThreads_;
    bool corsEnabled_;

    std::unordered_map<std::string, HandlerFunc> handlers_;

    std::thread acceptThread_;
    std::vector<std::thread> workerThreads_;
    mutable std::mutex mutex_;
};

class RESTServer {
public:
    RESTServer();
    ~RESTServer();

    bool start(const std::string& address = "0.0.0.0", uint16_t port = 8080, size_t numThreads = 4);
    void stop();
    bool isRunning() const;

    DataSetManager& getDataManager() { return dataManager_; }

private:
    void setupRoutes();

    HTTPServer::Response handleHealth(const HTTPServer::Request& req);
    HTTPServer::Response handleInfo(const HTTPServer::Request& req);

    HTTPServer::Response handleListDatasets(const HTTPServer::Request& req);
    HTTPServer::Response handleLoadDataset(const HTTPServer::Request& req);
    HTTPServer::Response handleUnloadDataset(const HTTPServer::Request& req);
    HTTPServer::Response handleDatasetInfo(const HTTPServer::Request& req);
    HTTPServer::Response handleClearCache(const HTTPServer::Request& req);

    HTTPServer::Response handleQueryPoint(const HTTPServer::Request& req);
    HTTPServer::Response handleQueryBatch(const HTTPServer::Request& req);
    HTTPServer::Response handleQueryCell(const HTTPServer::Request& req);
    HTTPServer::Response handleQueryGradient(const HTTPServer::Request& req);
    HTTPServer::Response handleQueryRegion(const HTTPServer::Request& req);

    HTTPServer::Response handleGetPointData(const HTTPServer::Request& req);
    HTTPServer::Response handleGetCellData(const HTTPServer::Request& req);

    HTTPServer::Response handleNotFound(const HTTPServer::Request& req);
    HTTPServer::Response handleError(int code, const std::string& message);

    bool parsePointParam(const HTTPServer::Request& req, Point3D& point);
    bool parseJsonBody(const std::string& body, std::vector<Point3D>& points);

    std::string jsonError(int code, const std::string& message);
    std::string jsonSuccess(const std::string& data);

    HTTPServer httpServer_;
    DataSetManager dataManager_;
};

}
