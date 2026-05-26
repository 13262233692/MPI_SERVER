#include "rest_server.h"
#include "logger.h"
#include "config.h"
#include <sstream>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <cstring>
#include <queue>
#include <condition_variable>
#include <fcntl.h>
#include <sys/stat.h>

namespace vtkpp {

static std::mutex g_socketMutex;
static std::queue<int> g_socketQueue;
static std::condition_variable g_socketCV;
static bool g_runningFlag = false;

HTTPServer::HTTPServer()
    : serverSocket_(-1)
    , port_(0)
    , running_(false)
    , numThreads_(4)
    , corsEnabled_(true)
{}

HTTPServer::~HTTPServer() {
    stop();
}

void HTTPServer::addRoute(const std::string& method, const std::string& path, HandlerFunc handler) {
    std::string key = method + ":" + path;
    handlers_[key] = handler;
}

bool HTTPServer::start(const std::string& address, uint16_t port, size_t numThreads) {
    address_ = address;
    port_ = port;
    numThreads_ = numThreads;

    serverSocket_ = socket(AF_INET, SOCK_STREAM, 0);
    if (serverSocket_ < 0) {
        LOG_ERROR << "Failed to create socket";
        return false;
    }

    int opt = 1;
    if (setsockopt(serverSocket_, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        LOG_ERROR << "Failed to set socket options";
        close(serverSocket_);
        return false;
    }

    sockaddr_in serverAddr;
    std::memset(&serverAddr, 0, sizeof(serverAddr));
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port = htons(port);
    
    if (address == "0.0.0.0") {
        serverAddr.sin_addr.s_addr = INADDR_ANY;
    } else {
        inet_pton(AF_INET, address.c_str(), &serverAddr.sin_addr);
    }

    if (bind(serverSocket_, reinterpret_cast<sockaddr*>(&serverAddr), sizeof(serverAddr)) < 0) {
        LOG_ERROR << "Failed to bind to " << address << ":" << port;
        close(serverSocket_);
        return false;
    }

    if (listen(serverSocket_, 128) < 0) {
        LOG_ERROR << "Failed to listen";
        close(serverSocket_);
        return false;
    }

    running_ = true;
    g_runningFlag = true;

    for (size_t i = 0; i < numThreads_; i++) {
        workerThreads_.emplace_back(&HTTPServer::workerThread, this);
    }

    acceptThread_ = std::thread(&HTTPServer::serverLoop, this);

    LOG_INFO << "HTTP server started on " << address << ":" << port 
             << " with " << numThreads << " worker threads";

    return true;
}

void HTTPServer::stop() {
    running_ = false;
    g_runningFlag = false;

    g_socketCV.notify_all();

    if (serverSocket_ >= 0) {
        close(serverSocket_);
        serverSocket_ = -1;
    }

    if (acceptThread_.joinable()) {
        acceptThread_.join();
    }

    for (auto& t : workerThreads_) {
        if (t.joinable()) {
            t.join();
        }
    }
    workerThreads_.clear();

    LOG_INFO << "HTTP server stopped";
}

void HTTPServer::serverLoop() {
    while (running_) {
        sockaddr_in clientAddr;
        socklen_t clientLen = sizeof(clientAddr);

        int clientSocket = accept(serverSocket_, 
                                  reinterpret_cast<sockaddr*>(&clientAddr), 
                                  &clientLen);

        if (clientSocket < 0) {
            if (running_) {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
            continue;
        }

        {
            std::lock_guard<std::mutex> lock(g_socketMutex);
            g_socketQueue.push(clientSocket);
        }
        g_socketCV.notify_one();
    }
}

void HTTPServer::workerThread() {
    while (running_) {
        int clientSocket = -1;

        {
            std::unique_lock<std::mutex> lock(g_socketMutex);
            g_socketCV.wait(lock, [] { return !g_socketQueue.empty() || !g_runningFlag; });
            
            if (!running_ && g_socketQueue.empty()) {
                break;
            }

            if (!g_socketQueue.empty()) {
                clientSocket = g_socketQueue.front();
                g_socketQueue.pop();
            }
        }

        if (clientSocket < 0) {
            continue;
        }

        try {
            const size_t BUFFER_SIZE = 65536;
            std::vector<char> buffer(BUFFER_SIZE);
            std::string requestStr;

            ssize_t bytesRead;
            while ((bytesRead = recv(clientSocket, buffer.data(), BUFFER_SIZE - 1, 0)) > 0) {
                buffer[bytesRead] = '\0';
                requestStr += buffer.data();

                if (requestStr.find("\r\n\r\n") != std::string::npos) {
                    break;
                }
            }

            Request request;
            Response response(400, "Bad Request");

            if (parseRequest(requestStr, request)) {
                response = handleRequest(request);
            }

            std::string responseStr = serializeResponse(response);
            send(clientSocket, responseStr.c_str(), responseStr.size(), 0);

        } catch (const std::exception& e) {
            LOG_ERROR << "Error handling request: " << e.what();
        }

        close(clientSocket);
    }
}

bool HTTPServer::parseRequest(const std::string& raw, Request& request) {
    std::istringstream iss(raw);
    std::string line;

    if (!std::getline(iss, line)) return false;

    size_t pos1 = line.find(' ');
    size_t pos2 = line.find(' ', pos1 + 1);
    if (pos1 == std::string::npos || pos2 == std::string::npos) return false;

    request.method = line.substr(0, pos1);
    std::string fullPath = line.substr(pos1 + 1, pos2 - pos1 - 1);

    size_t queryPos = fullPath.find('?');
    if (queryPos != std::string::npos) {
        request.path = fullPath.substr(0, queryPos);
        std::string queryStr = fullPath.substr(queryPos + 1);

        size_t paramStart = 0;
        while (paramStart < queryStr.size()) {
            size_t ampPos = queryStr.find('&', paramStart);
            std::string param = queryStr.substr(paramStart, 
                (ampPos == std::string::npos ? queryStr.size() : ampPos) - paramStart);
            
            size_t eqPos = param.find('=');
            if (eqPos != std::string::npos) {
                std::string key = param.substr(0, eqPos);
                std::string value = param.substr(eqPos + 1);
                request.queryParams[key] = value;
            }

            if (ampPos == std::string::npos) break;
            paramStart = ampPos + 1;
        }
    } else {
        request.path = fullPath;
    }

    while (std::getline(iss, line) && line != "\r") {
        if (line.empty()) break;
        size_t colonPos = line.find(':');
        if (colonPos != std::string::npos) {
            std::string key = line.substr(0, colonPos);
            std::string value = line.substr(colonPos + 1);
            while (!value.empty() && (value[0] == ' ' || value[0] == '\t')) {
                value.erase(0, 1);
            }
            while (!value.empty() && (value.back() == '\r')) {
                value.pop_back();
            }
            request.headers[key] = value;
        }
    }

    size_t bodyPos = raw.find("\r\n\r\n");
    if (bodyPos != std::string::npos) {
        request.body = raw.substr(bodyPos + 4);
    }

    return true;
}

std::string HTTPServer::serializeResponse(const Response& response) {
    std::ostringstream oss;

    std::string statusText = "OK";
    if (response.statusCode == 200) statusText = "OK";
    else if (response.statusCode == 201) statusText = "Created";
    else if (response.statusCode == 400) statusText = "Bad Request";
    else if (response.statusCode == 401) statusText = "Unauthorized";
    else if (response.statusCode == 404) statusText = "Not Found";
    else if (response.statusCode == 500) statusText = "Internal Server Error";

    oss << "HTTP/1.1 " << response.statusCode << " " << statusText << "\r\n";

    for (const auto& h : response.headers) {
        oss << h.first << ": " << h.second << "\r\n";
    }

    oss << "Content-Length: " << response.body.size() << "\r\n";
    oss << "Connection: close\r\n";
    oss << "\r\n";
    oss << response.body;

    return oss.str();
}

HTTPServer::Response HTTPServer::handleRequest(const Request& request) {
    if (request.method == "OPTIONS") {
        return handleOptions(request);
    }

    std::string key = request.method + ":" + request.path;
    auto it = handlers_.find(key);

    if (it != handlers_.end()) {
        Response resp = it->second(request);
        if (corsEnabled_) {
            resp.headers["Access-Control-Allow-Origin"] = "*";
            resp.headers["Access-Control-Allow-Methods"] = "GET, POST, PUT, DELETE, OPTIONS";
            resp.headers["Access-Control-Allow-Headers"] = "Content-Type, Authorization";
        }
        return resp;
    }

    for (const auto& h : handlers_) {
        const std::string& pattern = h.first;
        size_t wildcard = pattern.find('*');
        if (wildcard != std::string::npos) {
            std::string prefix = pattern.substr(0, wildcard);
            if (key.substr(0, prefix.size()) == prefix) {
                Response resp = h.second(request);
                if (corsEnabled_) {
                    resp.headers["Access-Control-Allow-Origin"] = "*";
                }
                return resp;
            }
        }
    }

    Response resp(404);
    resp.setJSON("{\"error\": \"Not Found\", \"path\": \"" + request.path + "\"}");
    if (corsEnabled_) {
        resp.headers["Access-Control-Allow-Origin"] = "*";
    }
    return resp;
}

HTTPServer::Response HTTPServer::handleOptions(const Request& request) {
    Response resp(200);
    resp.headers["Access-Control-Allow-Origin"] = "*";
    resp.headers["Access-Control-Allow-Methods"] = "GET, POST, PUT, DELETE, OPTIONS";
    resp.headers["Access-Control-Allow-Headers"] = "Content-Type, Authorization";
    resp.headers["Access-Control-Max-Age"] = "86400";
    return resp;
}

RESTServer::RESTServer() {}

RESTServer::~RESTServer() {
    stop();
}

bool RESTServer::start(const std::string& address, uint16_t port, size_t numThreads) {
    setupRoutes();
    return httpServer_.start(address, port, numThreads);
}

void RESTServer::stop() {
    httpServer_.stop();
}

bool RESTServer::isRunning() const {
    return httpServer_.isRunning();
}

void RESTServer::setupRoutes() {
    httpServer_.addRoute("GET", "/health", 
        std::bind(&RESTServer::handleHealth, this, std::placeholders::_1));
    httpServer_.addRoute("GET", "/api/info", 
        std::bind(&RESTServer::handleInfo, this, std::placeholders::_1));

    httpServer_.addRoute("GET", "/api/datasets", 
        std::bind(&RESTServer::handleListDatasets, this, std::placeholders::_1));
    httpServer_.addRoute("POST", "/api/datasets", 
        std::bind(&RESTServer::handleLoadDataset, this, std::placeholders::_1));
    httpServer_.addRoute("DELETE", "/api/datasets/*", 
        std::bind(&RESTServer::handleUnloadDataset, this, std::placeholders::_1));
    httpServer_.addRoute("GET", "/api/datasets/*", 
        std::bind(&RESTServer::handleDatasetInfo, this, std::placeholders::_1));
    httpServer_.addRoute("POST", "/api/datasets/clear", 
        std::bind(&RESTServer::handleClearCache, this, std::placeholders::_1));

    httpServer_.addRoute("POST", "/api/query/point", 
        std::bind(&RESTServer::handleQueryPoint, this, std::placeholders::_1));
    httpServer_.addRoute("POST", "/api/query/batch", 
        std::bind(&RESTServer::handleQueryBatch, this, std::placeholders::_1));
    httpServer_.addRoute("POST", "/api/query/cell", 
        std::bind(&RESTServer::handleQueryCell, this, std::placeholders::_1));
    httpServer_.addRoute("POST", "/api/query/gradient", 
        std::bind(&RESTServer::handleQueryGradient, this, std::placeholders::_1));
    httpServer_.addRoute("POST", "/api/query/region", 
        std::bind(&RESTServer::handleQueryRegion, this, std::placeholders::_1));

    httpServer_.addRoute("GET", "/api/data/point/*", 
        std::bind(&RESTServer::handleGetPointData, this, std::placeholders::_1));
    httpServer_.addRoute("GET", "/api/data/cell/*", 
        std::bind(&RESTServer::handleGetCellData, this, std::placeholders::_1));
}

HTTPServer::Response RESTServer::handleHealth(const HTTPServer::Request& req) {
    HTTPServer::Response resp;
    resp.setJSON("{\"status\": \"healthy\", \"service\": \"vtk-post-processor\"}");
    return resp;
}

HTTPServer::Response RESTServer::handleInfo(const HTTPServer::Request& req) {
    HTTPServer::Response resp;
    
    auto datasets = dataManager_.getLoadedDatasets();
    std::ostringstream oss;
    oss << "{\"version\": \"1.0.0\", \"loadedDatasets\": [";
    for (size_t i = 0; i < datasets.size(); i++) {
        if (i > 0) oss << ", ";
        oss << "\"" << datasets[i] << "\"";
    }
    oss << "]}";
    resp.setJSON(oss.str());
    return resp;
}

HTTPServer::Response RESTServer::handleListDatasets(const HTTPServer::Request& req) {
    HTTPServer::Response resp;
    
    auto datasets = dataManager_.getLoadedDatasets();
    std::ostringstream oss;
    oss << "{\"datasets\": [";
    for (size_t i = 0; i < datasets.size(); i++) {
        if (i > 0) oss << ", ";
        auto ds = dataManager_.getDataSet(datasets[i]);
        oss << "{\"name\": \"" << datasets[i] << "\", "
            << "\"points\": " << ds->data.points.size() << ", "
            << "\"pointDataArrays\": " << ds->data.pointData.size() << ", "
            << "\"cellDataArrays\": " << ds->data.cellData.size() << "}";
    }
    oss << "]}";
    resp.setJSON(oss.str());
    return resp;
}

HTTPServer::Response RESTServer::handleLoadDataset(const HTTPServer::Request& req) {
    size_t namePos = req.body.find("\"name\"");
    size_t pathPos = req.body.find("\"path\"");

    std::string name, path;

    if (namePos != std::string::npos) {
        size_t start = req.body.find('"', namePos + 6) + 1;
        size_t end = req.body.find('"', start);
        name = req.body.substr(start, end - start);
    }

    if (pathPos != std::string::npos) {
        size_t start = req.body.find('"', pathPos + 6) + 1;
        size_t end = req.body.find('"', start);
        path = req.body.substr(start, end - start);
    }

    if (name.empty() || path.empty()) {
        return handleError(400, "Missing name or path");
    }

    if (dataManager_.loadDataSet(name, path)) {
        HTTPServer::Response resp;
        resp.setJSON("{\"success\": true, \"name\": \"" + name + "\"}");
        return resp;
    }

    return handleError(500, "Failed to load dataset");
}

HTTPServer::Response RESTServer::handleUnloadDataset(const HTTPServer::Request& req) {
    std::string name = req.path.substr(14);

    if (dataManager_.unloadDataSet(name)) {
        HTTPServer::Response resp;
        resp.setJSON("{\"success\": true, \"name\": \"" + name + "\"}");
        return resp;
    }

    return handleError(404, "Dataset not found");
}

HTTPServer::Response RESTServer::handleClearCache(const HTTPServer::Request& req) {
    dataManager_.clearCache();
    HTTPServer::Response resp;
    resp.setJSON("{\"success\": true, \"message\": \"Cache cleared\"}");
    return resp;
}

HTTPServer::Response RESTServer::handleDatasetInfo(const HTTPServer::Request& req) {
    std::string name = req.path.substr(14);
    auto ds = dataManager_.getDataSet(name);

    if (!ds) {
        return handleError(404, "Dataset not found");
    }

    std::ostringstream oss;
    oss << "{\"name\": \"" << name << "\", "
        << "\"points\": " << ds->data.points.size() << ", "
        << "\"cells\": " << ds->data.cells.size() << ", "
        << "\"pointData\": [";
    
    for (size_t i = 0; i < ds->data.pointData.size(); i++) {
        if (i > 0) oss << ", ";
        oss << "{\"name\": \"" << ds->data.pointData[i].name << "\", "
            << "\"components\": " << ds->data.pointData[i].numComponents << "}";
    }
    oss << "], \"cellData\": [";
    
    for (size_t i = 0; i < ds->data.cellData.size(); i++) {
        if (i > 0) oss << ", ";
        oss << "{\"name\": \"" << ds->data.cellData[i].name << "\", "
            << "\"components\": " << ds->data.cellData[i].numComponents << "}";
    }
    oss << "]}";

    HTTPServer::Response resp;
    resp.setJSON(oss.str());
    return resp;
}

HTTPServer::Response RESTServer::handleQueryPoint(const HTTPServer::Request& req) {
    std::string datasetName;
    double x = 0, y = 0, z = 0;
    std::string field;

    size_t dsPos = req.body.find("\"dataset\"");
    if (dsPos != std::string::npos) {
        size_t start = req.body.find('"', dsPos + 9) + 1;
        size_t end = req.body.find('"', start);
        datasetName = req.body.substr(start, end - start);
    }

    size_t xPos = req.body.find("\"x\"");
    if (xPos != std::string::npos) {
        size_t start = req.body.find(':', xPos) + 1;
        x = std::stod(req.body.substr(start));
    }

    size_t yPos = req.body.find("\"y\"");
    if (yPos != std::string::npos) {
        size_t start = req.body.find(':', yPos) + 1;
        y = std::stod(req.body.substr(start));
    }

    size_t zPos = req.body.find("\"z\"");
    if (zPos != std::string::npos) {
        size_t start = req.body.find(':', zPos) + 1;
        z = std::stod(req.body.substr(start));
    }

    size_t fPos = req.body.find("\"field\"");
    if (fPos != std::string::npos) {
        size_t start = req.body.find('"', fPos + 7) + 1;
        size_t end = req.body.find('"', start);
        field = req.body.substr(start, end - start);
    }

    if (datasetName.empty()) {
        return handleError(400, "Missing dataset name");
    }

    QueryResult result;
    if (dataManager_.queryPressure(datasetName, Point3D(x, y, z), result, field)) {
        HTTPServer::Response resp;
        std::ostringstream oss;
        oss << "{\"success\": true, "
            << "\"point\": {\"x\": " << x << ", \"y\": " << y << ", \"z\": " << z << "}, "
            << "\"value\": " << result.value << ", "
            << "\"distance\": " << result.distance << "}";
        resp.setJSON(oss.str());
        return resp;
    }

    return handleError(500, result.errorMessage);
}

HTTPServer::Response RESTServer::handleQueryBatch(const HTTPServer::Request& req) {
    std::string datasetName;
    std::vector<Point3D> points;
    std::string field;

    size_t dsPos = req.body.find("\"dataset\"");
    if (dsPos != std::string::npos) {
        size_t start = req.body.find('"', dsPos + 9) + 1;
        size_t end = req.body.find('"', start);
        datasetName = req.body.substr(start, end - start);
    }

    size_t pointsPos = req.body.find("\"points\"");
    if (pointsPos != std::string::npos) {
        size_t arrayStart = req.body.find('[', pointsPos);
        size_t arrayEnd = req.body.find(']', arrayStart);
        std::string arrayStr = req.body.substr(arrayStart + 1, arrayEnd - arrayStart - 1);

        size_t pos = 0;
        while (pos < arrayStr.size()) {
            size_t objStart = arrayStr.find('{', pos);
            if (objStart == std::string::npos) break;
            size_t objEnd = arrayStr.find('}', objStart);
            if (objEnd == std::string::npos) break;

            std::string obj = arrayStr.substr(objStart, objEnd - objStart + 1);
            double x = 0, y = 0, z = 0;

            size_t xPos = obj.find("\"x\"");
            if (xPos != std::string::npos) {
                size_t s = obj.find(':', xPos) + 1;
                x = std::stod(obj.substr(s));
            }
            size_t yPos = obj.find("\"y\"");
            if (yPos != std::string::npos) {
                size_t s = obj.find(':', yPos) + 1;
                y = std::stod(obj.substr(s));
            }
            size_t zPos = obj.find("\"z\"");
            if (zPos != std::string::npos) {
                size_t s = obj.find(':', zPos) + 1;
                z = std::stod(obj.substr(s));
            }

            points.emplace_back(x, y, z);
            pos = objEnd + 1;
        }
    }

    if (datasetName.empty() || points.empty()) {
        return handleError(400, "Missing dataset or points");
    }

    std::vector<QueryResult> results;
    if (dataManager_.batchQueryPressure(datasetName, points, results, field)) {
        std::ostringstream oss;
        oss << "{\"success\": true, \"results\": [";
        for (size_t i = 0; i < results.size(); i++) {
            if (i > 0) oss << ", ";
            oss << "{\"x\": " << results[i].queryPoint.x 
                << ", \"y\": " << results[i].queryPoint.y
                << ", \"z\": " << results[i].queryPoint.z
                << ", \"value\": " << results[i].value
                << ", \"success\": " << (results[i].success ? "true" : "false") << "}";
        }
        oss << "]}";

        HTTPServer::Response resp;
        resp.setJSON(oss.str());
        return resp;
    }

    return handleError(500, "Batch query failed");
}

HTTPServer::Response RESTServer::handleQueryCell(const HTTPServer::Request& req) {
    return handleQueryPoint(req);
}

HTTPServer::Response RESTServer::handleQueryGradient(const HTTPServer::Request& req) {
    std::string datasetName;
    std::string fieldName;
    double minX = 0, minY = 0, minZ = 0;
    double maxX = 0, maxY = 0, maxZ = 0;

    size_t dsPos = req.body.find("\"dataset\"");
    if (dsPos != std::string::npos) {
        size_t start = req.body.find('"', dsPos + 9) + 1;
        size_t end = req.body.find('"', start);
        datasetName = req.body.substr(start, end - start);
    }

    size_t fPos = req.body.find("\"field\"");
    if (fPos != std::string::npos) {
        size_t start = req.body.find('"', fPos + 7) + 1;
        size_t end = req.body.find('"', start);
        fieldName = req.body.substr(start, end - start);
    }

    auto getDouble = [&](const char* key, double& val) {
        size_t pos = req.body.find(std::string("\"") + key + "\"");
        if (pos != std::string::npos) {
            size_t start = req.body.find(':', pos) + 1;
            val = std::stod(req.body.substr(start));
        }
    };

    getDouble("minX", minX);
    getDouble("minY", minY);
    getDouble("minZ", minZ);
    getDouble("maxX", maxX);
    getDouble("maxY", maxY);
    getDouble("maxZ", maxZ);

    if (datasetName.empty()) {
        return handleError(400, "Missing dataset name");
    }

    BoundingBox bounds(Point3D(minX, minY, minZ), Point3D(maxX, maxY, maxZ));
    GradientResult result;

    if (dataManager_.queryRegionGradient(datasetName, bounds, result, fieldName)) {
        HTTPServer::Response resp;
        std::ostringstream oss;
        oss << "{"
            << "\"success\": true,"
            << "\"bounds\": {"
            << "  \"min\": {\"x\": " << result.bounds.min.x << ", \"y\": " << result.bounds.min.y << ", \"z\": " << result.bounds.min.z << "},"
            << "  \"max\": {\"x\": " << result.bounds.max.x << ", \"y\": " << result.bounds.max.y << ", \"z\": " << result.bounds.max.z << "}"
            << "},"
            << "\"numSamples\": " << result.numSamples << ","
            << "\"gradient\": {\"x\": " << result.gradient.x << ", \"y\": " << result.gradient.y << ", \"z\": " << result.gradient.z << "},"
            << "\"gradientMagnitude\": " << result.gradientMagnitude << ","
            << "\"meanValue\": " << result.meanValue << ","
            << "\"minValue\": " << result.minValue << ","
            << "\"maxValue\": " << result.maxValue << ","
            << "\"valueVariance\": " << result.valueVariance
            << "}";
        resp.setJSON(oss.str());
        return resp;
    }

    return handleError(500, result.errorMessage);
}

HTTPServer::Response RESTServer::handleQueryRegion(const HTTPServer::Request& req) {
    std::string datasetName;
    std::string fieldName;
    double minX = 0, minY = 0, minZ = 0;
    double maxX = 0, maxY = 0, maxZ = 0;

    size_t dsPos = req.body.find("\"dataset\"");
    if (dsPos != std::string::npos) {
        size_t start = req.body.find('"', dsPos + 9) + 1;
        size_t end = req.body.find('"', start);
        datasetName = req.body.substr(start, end - start);
    }

    size_t fPos = req.body.find("\"field\"");
    if (fPos != std::string::npos) {
        size_t start = req.body.find('"', fPos + 7) + 1;
        size_t end = req.body.find('"', start);
        fieldName = req.body.substr(start, end - start);
    }

    auto getDouble = [&](const char* key, double& val) {
        size_t pos = req.body.find(std::string("\"") + key + "\"");
        if (pos != std::string::npos) {
            size_t start = req.body.find(':', pos) + 1;
            val = std::stod(req.body.substr(start));
        }
    };

    getDouble("minX", minX);
    getDouble("minY", minY);
    getDouble("minZ", minZ);
    getDouble("maxX", maxX);
    getDouble("maxY", maxY);
    getDouble("maxZ", maxZ);

    if (datasetName.empty()) {
        return handleError(400, "Missing dataset name");
    }

    BoundingBox bounds(Point3D(minX, minY, minZ), Point3D(maxX, maxY, maxZ));
    RegionQueryResult result;

    if (dataManager_.queryRegionStatistics(datasetName, bounds, result, fieldName)) {
        HTTPServer::Response resp;
        std::ostringstream oss;
        oss << "{"
            << "\"success\": true,"
            << "\"bounds\": {"
            << "  \"min\": {\"x\": " << result.bounds.min.x << ", \"y\": " << result.bounds.min.y << ", \"z\": " << result.bounds.min.z << "},"
            << "  \"max\": {\"x\": " << result.bounds.max.x << ", \"y\": " << result.bounds.max.y << ", \"z\": " << result.bounds.max.z << "}"
            << "},"
            << "\"numPoints\": " << result.numPoints << ","
            << "\"meanValue\": " << result.meanValue << ","
            << "\"minValue\": " << result.minValue << ","
            << "\"maxValue\": " << result.maxValue << ","
            << "\"stdDev\": " << result.stdDev << ","
            << "\"centroid\": {\"x\": " << result.centroid.x << ", \"y\": " << result.centroid.y << ", \"z\": " << result.centroid.z << "}"
            << "}";
        resp.setJSON(oss.str());
        return resp;
    }

    return handleError(500, result.errorMessage);
}

HTTPServer::Response RESTServer::handleGetPointData(const HTTPServer::Request& req) {
    return HTTPServer::Response(501, "Not implemented");
}

HTTPServer::Response RESTServer::handleGetCellData(const HTTPServer::Request& req) {
    return HTTPServer::Response(501, "Not implemented");
}

HTTPServer::Response RESTServer::handleNotFound(const HTTPServer::Request& req) {
    return HTTPServer::Response(404, "Not Found");
}

HTTPServer::Response RESTServer::handleError(int code, const std::string& message) {
    HTTPServer::Response resp(code);
    resp.setJSON("{\"error\": \"" + message + "\"}");
    return resp;
}

bool RESTServer::parsePointParam(const HTTPServer::Request& req, Point3D& point) {
    auto xIt = req.queryParams.find("x");
    auto yIt = req.queryParams.find("y");
    auto zIt = req.queryParams.find("z");

    if (xIt == req.queryParams.end() || yIt == req.queryParams.end() || 
        zIt == req.queryParams.end()) {
        return false;
    }

    point.x = std::stod(xIt->second);
    point.y = std::stod(yIt->second);
    point.z = std::stod(zIt->second);
    return true;
}

bool RESTServer::parseJsonBody(const std::string& body, std::vector<Point3D>& points) {
    return false;
}

std::string RESTServer::jsonError(int code, const std::string& message) {
    return "{\"error\": \"" + message + "\", \"code\": " + std::to_string(code) + "}";
}

std::string RESTServer::jsonSuccess(const std::string& data) {
    return "{\"success\": true, \"data\": " + data + "}";
}

}
