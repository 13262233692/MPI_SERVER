#include "vtk_parser.h"
#include "logger.h"
#include <algorithm>
#include <cstring>
#include <cstdint>
#include <sstream>
#include <iomanip>
#include <sys/stat.h>

namespace vtkpp {

static void swapBytes(void* data, size_t size) {
    uint8_t* bytes = static_cast<uint8_t*>(data);
    for (size_t i = 0; i < size / 2; i++) {
        std::swap(bytes[i], bytes[size - 1 - i]);
    }
}

static bool isBigEndian() {
    uint16_t x = 1;
    return *(reinterpret_cast<uint8_t*>(&x)) == 0;
}

VTKParser::VTKParser()
    : chunkSize_(64 * 1024)
    , headerSize_(0)
{
    readBuffer_.resize(chunkSize_);
}

VTKParser::~VTKParser() {
    close();
}

bool VTKParser::open(const std::string& filepath) {
    close();

    filepath_ = filepath;
    file_.open(filepath, std::ios::binary);
    if (!file_.is_open()) {
        LOG_ERROR << "Failed to open file: " << filepath;
        return false;
    }

    struct stat st;
    if (stat(filepath.c_str(), &st) == 0) {
        fileInfo_.fileSize = st.st_size;
    } else {
        fileInfo_.fileSize = 0;
    }

    if (!scanFile()) {
        LOG_ERROR << "Failed to scan file: " << filepath;
        close();
        return false;
    }

    return true;
}

void VTKParser::close() {
    if (file_.is_open()) {
        file_.close();
    }
    filepath_.clear();
    dataArrayInfo_.clear();
    headerSize_ = 0;
}

bool VTKParser::scanFile() {
    std::string header;
    if (!parseLegacyHeader()) {
        LOG_ERROR << "Failed to parse VTK header";
        return false;
    }

    if (fileInfo_.format == DataSet::LEGACY_BINARY) {
        return scanLegacyBinary();
    } else if (fileInfo_.format == DataSet::LEGACY_ASCII) {
        return scanLegacyAscii();
    }

    return false;
}

size_t VTKParser::readLine(std::string& line) {
    line.clear();
    char c;
    size_t bytesRead = 0;

    while (file_.get(c)) {
        bytesRead++;
        if (c == '\n') {
            break;
        }
        if (c != '\r') {
            line += c;
        }
    }

    return bytesRead;
}

void VTKParser::skipWhitespace() {
    char c;
    while (file_.get(c)) {
        if (!std::isspace(c)) {
            file_.unget();
            break;
        }
    }
}

bool VTKParser::expectKeyword(const std::string& keyword) {
    std::string line;
    readLine(line);

    size_t pos = line.find(keyword);
    if (pos == std::string::npos) {
        LOG_ERROR << "Expected keyword '" << keyword << "', got: " << line;
        return false;
    }
    return true;
}

bool VTKParser::parseLegacyHeader() {
    std::string line;

    readLine(line);
    if (line.find("# vtk DataFile") == std::string::npos) {
        LOG_ERROR << "Invalid VTK file header";
        return false;
    }

    if (line.find("Version") != std::string::npos) {
        size_t verPos = line.find("Version");
        if (verPos != std::string::npos) {
            fileInfo_.version = line.substr(verPos + 8);
        }
    }

    readLine(line);

    readLine(line);
    if (line.find("BINARY") != std::string::npos) {
        fileInfo_.format = DataSet::LEGACY_BINARY;
    } else if (line.find("ASCII") != std::string::npos) {
        fileInfo_.format = DataSet::LEGACY_ASCII;
    } else {
        LOG_ERROR << "Unknown file format: " << line;
        return false;
    }

    readLine(line);
    return parseDataSetType(line);
}

bool VTKParser::parseDataSetType(const std::string& line) {
    if (line.find("UNSTRUCTURED_GRID") != std::string::npos) {
        fileInfo_.dataSetType = DataSet::UNSTRUCTURED_GRID;
    } else if (line.find("STRUCTURED_POINTS") != std::string::npos) {
        fileInfo_.dataSetType = DataSet::STRUCTURED_POINTS;
    } else if (line.find("STRUCTURED_GRID") != std::string::npos) {
        fileInfo_.dataSetType = DataSet::STRUCTURED_GRID;
    } else if (line.find("RECTILINEAR_GRID") != std::string::npos) {
        fileInfo_.dataSetType = DataSet::RECTILINEAR_GRID;
    } else if (line.find("POLYDATA") != std::string::npos) {
        fileInfo_.dataSetType = DataSet::POLYDATA;
    } else {
        LOG_ERROR << "Unsupported dataset type: " << line;
        return false;
    }
    return true;
}

size_t VTKParser::getCellVertexCount(Cell::Type type) {
    switch (type) {
        case Cell::VERTEX: return 1;
        case Cell::LINE: return 2;
        case Cell::TRIANGLE: return 3;
        case Cell::QUAD: return 4;
        case Cell::TETRA: return 4;
        case Cell::PYRAMID: return 5;
        case Cell::WEDGE: return 6;
        case Cell::HEXAHEDRON: return 8;
        default: return 0;
    }
}

DataArray::DataType VTKParser::stringToDataType(const std::string& str) {
    if (str == "char" || str == "int8") return DataArray::INT8;
    if (str == "unsigned_char" || str == "uint8") return DataArray::UINT8;
    if (str == "short" || str == "int16") return DataArray::INT16;
    if (str == "unsigned_short" || str == "uint16") return DataArray::UINT16;
    if (str == "int" || str == "int32") return DataArray::INT32;
    if (str == "unsigned_int" || str == "uint32") return DataArray::UINT32;
    if (str == "long" || str == "int64") return DataArray::INT64;
    if (str == "unsigned_long" || str == "uint64") return DataArray::UINT64;
    if (str == "float" || str == "float32") return DataArray::FLOAT32;
    if (str == "double" || str == "float64") return DataArray::FLOAT64;
    return DataArray::FLOAT32;
}

size_t VTKParser::getDataTypeSize(DataArray::DataType type) {
    switch (type) {
        case DataArray::INT8:
        case DataArray::UINT8:
            return 1;
        case DataArray::INT16:
        case DataArray::UINT16:
            return 2;
        case DataArray::INT32:
        case DataArray::UINT32:
        case DataArray::FLOAT32:
            return 4;
        case DataArray::INT64:
        case DataArray::UINT64:
        case DataArray::FLOAT64:
            return 8;
        default:
            return 4;
    }
}

bool VTKParser::scanLegacyBinary() {
    std::string line;

    while (readLine(line)) {
        if (line.find("DIMENSIONS") != std::string::npos) {
            std::istringstream iss(line);
            std::string keyword;
            iss >> keyword >> fileInfo_.dimensions[0] >> fileInfo_.dimensions[1] >> fileInfo_.dimensions[2];
            fileInfo_.numPoints = fileInfo_.dimensions[0] * fileInfo_.dimensions[1] * fileInfo_.dimensions[2];
            LOG_INFO << "Structured grid dimensions: " << fileInfo_.dimensions[0] 
                     << " x " << fileInfo_.dimensions[1] << " x " << fileInfo_.dimensions[2] 
                     << " = " << fileInfo_.numPoints << " points";
        }
        else if (line.find("ORIGIN") != std::string::npos) {
            std::istringstream iss(line);
            std::string keyword;
            iss >> keyword >> fileInfo_.origin[0] >> fileInfo_.origin[1] >> fileInfo_.origin[2];
            LOG_INFO << "Grid origin: (" << fileInfo_.origin[0] << ", " 
                     << fileInfo_.origin[1] << ", " << fileInfo_.origin[2] << ")";
        }
        else if (line.find("SPACING") != std::string::npos) {
            std::istringstream iss(line);
            std::string keyword;
            iss >> keyword >> fileInfo_.spacing[0] >> fileInfo_.spacing[1] >> fileInfo_.spacing[2];
            LOG_INFO << "Grid spacing: (" << fileInfo_.spacing[0] << ", " 
                     << fileInfo_.spacing[1] << ", " << fileInfo_.spacing[2] << ")";
        }
        else if (line.find("POINTS") != std::string::npos) {
            std::istringstream iss(line);
            std::string keyword;
            iss >> keyword >> fileInfo_.numPoints;
            fileInfo_.pointsOffset = file_.tellg();
            file_.seekg(fileInfo_.numPoints * 3 * sizeof(float), std::ios::cur);
            LOG_INFO << "Found " << fileInfo_.numPoints << " points";
        }
        else if (line.find("CELLS") != std::string::npos) {
            std::istringstream iss(line);
            std::string keyword;
            size_t totalSize;
            iss >> keyword >> fileInfo_.numCells >> totalSize;
            fileInfo_.cellsOffset = file_.tellg();
            file_.seekg(totalSize * sizeof(int), std::ios::cur);
            LOG_INFO << "Found " << fileInfo_.numCells << " cells";
        }
        else if (line.find("CELL_TYPES") != std::string::npos) {
            file_.seekg(fileInfo_.numCells * sizeof(int), std::ios::cur);
        }
        else if (line.find("POINT_DATA") != std::string::npos) {
            std::istringstream iss(line);
            std::string keyword;
            size_t numTuples;
            iss >> keyword >> numTuples;

            while (true) {
                std::streampos pos = file_.tellg();
                if (!readLine(line)) break;
                if (line.empty()) continue;
                if (line.find("CELL_DATA") != std::string::npos) {
                    file_.seekg(pos);
                    break;
                }
                if (line.find("SCALARS") != std::string::npos || 
                    line.find("VECTORS") != std::string::npos) {
                    std::istringstream dataIss(line);
                    std::string dataType, name, dataTypeName;
                    size_t numComp = 1;

                    dataIss >> dataType >> name >> dataTypeName;
                    if (dataType == "VECTORS") {
                        numComp = 3;
                    } else {
                        dataIss >> numComp;
                    }

                    DataArrayInfo info;
                    info.name = name;
                    info.type = stringToDataType(dataTypeName);
                    info.numComponents = numComp;
                    info.numTuples = numTuples;
                    info.offset = file_.tellg();
                    info.isPointData = true;

                    if (dataType == "SCALARS") {
                        std::string lookupLine;
                        readLine(lookupLine);
                    }

                    info.offset = file_.tellg();
                    dataArrayInfo_[name] = info;
                    fileInfo_.pointDataArrays.push_back(name);

                    size_t dataSize = numTuples * numComp * getDataTypeSize(info.type);
                    file_.seekg(dataSize, std::ios::cur);

                    LOG_INFO << "Found point data array: " << name 
                             << " (" << numTuples << " x " << numComp << ")";
                }
            }
        }
        else if (line.find("CELL_DATA") != std::string::npos) {
            std::istringstream iss(line);
            std::string keyword;
            size_t numTuples;
            iss >> keyword >> numTuples;

            while (readLine(line)) {
                if (line.empty()) continue;
                if (line.find("SCALARS") != std::string::npos || 
                    line.find("VECTORS") != std::string::npos) {
                    std::istringstream dataIss(line);
                    std::string dataType, name, dataTypeName;
                    size_t numComp = 1;

                    dataIss >> dataType >> name >> dataTypeName;
                    if (dataType == "VECTORS") {
                        numComp = 3;
                    } else {
                        dataIss >> numComp;
                    }

                    DataArrayInfo info;
                    info.name = name;
                    info.type = stringToDataType(dataTypeName);
                    info.numComponents = numComp;
                    info.numTuples = numTuples;
                    info.isPointData = false;

                    if (dataType == "SCALARS") {
                        std::string lookupLine;
                        readLine(lookupLine);
                    }

                    info.offset = file_.tellg();
                    dataArrayInfo_[name] = info;
                    fileInfo_.cellDataArrays.push_back(name);

                    size_t dataSize = numTuples * numComp * getDataTypeSize(info.type);
                    file_.seekg(dataSize, std::ios::cur);

                    LOG_INFO << "Found cell data array: " << name 
                             << " (" << numTuples << " x " << numComp << ")";
                }
            }
        }
    }

    LOG_INFO << "VTK file scan complete: " << fileInfo_.numPoints 
             << " points, " << fileInfo_.numCells << " cells";
    return true;
}

bool VTKParser::scanLegacyAscii() {
    return scanLegacyBinary();
}

bool VTKParser::scanXML() {
    LOG_WARN << "XML VTK format parsing not fully implemented";
    return false;
}

bool VTKParser::readPointsRange(size_t startIdx, size_t count, std::vector<Point3D>& points) {
    if (!file_.is_open()) return false;
    if (startIdx + count > fileInfo_.numPoints) {
        count = fileInfo_.numPoints - startIdx;
    }
    if (count == 0) return true;

    points.resize(count);

    size_t offset = fileInfo_.pointsOffset + startIdx * 3 * sizeof(float);
    file_.clear();
    file_.seekg(offset);

    std::vector<float> buffer(count * 3);
    file_.read(reinterpret_cast<char*>(buffer.data()), count * 3 * sizeof(float));

    for (size_t i = 0; i < count; i++) {
        points[i].x = buffer[i * 3];
        points[i].y = buffer[i * 3 + 1];
        points[i].z = buffer[i * 3 + 2];
    }

    return true;
}

bool VTKParser::readCellsRange(size_t startIdx, size_t count, std::vector<Cell>& cells) {
    if (!file_.is_open()) return false;
    if (startIdx + count > fileInfo_.numCells) {
        count = fileInfo_.numCells - startIdx;
    }
    if (count == 0) return true;

    cells.resize(count);

    LOG_WARN << "Reading cells in binary mode - this may need adjustment based on VTK format";
    return true;
}

bool VTKParser::readPointDataArray(const std::string& name, size_t startIdx, size_t count, DataArray& array) {
    auto it = dataArrayInfo_.find(name);
    if (it == dataArrayInfo_.end() || !it->second.isPointData) {
        return false;
    }

    const DataArrayInfo& info = it->second;
    if (startIdx + count > info.numTuples) {
        count = info.numTuples - startIdx;
    }

    array.name = name;
    array.dataType = info.type;
    array.numComponents = info.numComponents;
    array.numTuples = count;

    size_t elemSize = getDataTypeSize(info.type);
    size_t byteOffset = info.offset + startIdx * info.numComponents * elemSize;
    size_t byteCount = count * info.numComponents * elemSize;

    array.rawData.resize(byteCount);
    file_.clear();
    file_.seekg(byteOffset);
    file_.read(reinterpret_cast<char*>(array.rawData.data()), byteCount);

    if (!isBigEndian() && fileInfo_.format == DataSet::LEGACY_BINARY) {
        size_t totalElements = count * info.numComponents;
        for (size_t i = 0; i < totalElements; i++) {
            swapBytes(array.rawData.data() + i * elemSize, elemSize);
        }
    }

    return true;
}

bool VTKParser::readCellDataArray(const std::string& name, size_t startIdx, size_t count, DataArray& array) {
    auto it = dataArrayInfo_.find(name);
    if (it == dataArrayInfo_.end() || it->second.isPointData) {
        return false;
    }

    const DataArrayInfo& info = it->second;
    if (startIdx + count > info.numTuples) {
        count = info.numTuples - startIdx;
    }

    array.name = name;
    array.dataType = info.type;
    array.numComponents = info.numComponents;
    array.numTuples = count;

    size_t elemSize = getDataTypeSize(info.type);
    size_t byteOffset = info.offset + startIdx * info.numComponents * elemSize;
    size_t byteCount = count * info.numComponents * elemSize;

    array.rawData.resize(byteCount);
    file_.clear();
    file_.seekg(byteOffset);
    file_.read(reinterpret_cast<char*>(array.rawData.data()), byteCount);

    if (!isBigEndian() && fileInfo_.format == DataSet::LEGACY_BINARY) {
        size_t totalElements = count * info.numComponents;
        for (size_t i = 0; i < totalElements; i++) {
            swapBytes(array.rawData.data() + i * elemSize, elemSize);
        }
    }

    return true;
}

bool VTKParser::readFullDataSet(DataSet& dataset) {
    dataset.type = fileInfo_.dataSetType;
    dataset.format = fileInfo_.format;

    dataset.dimensions[0] = fileInfo_.dimensions[0];
    dataset.dimensions[1] = fileInfo_.dimensions[1];
    dataset.dimensions[2] = fileInfo_.dimensions[2];
    dataset.spacing[0] = fileInfo_.spacing[0];
    dataset.spacing[1] = fileInfo_.spacing[1];
    dataset.spacing[2] = fileInfo_.spacing[2];
    dataset.origin[0] = fileInfo_.origin[0];
    dataset.origin[1] = fileInfo_.origin[1];
    dataset.origin[2] = fileInfo_.origin[2];

    if (fileInfo_.dataSetType == DataSet::STRUCTURED_POINTS) {
        dataset.points.resize(fileInfo_.numPoints);
        for (size_t i = 0; i < fileInfo_.numPoints; i++) {
            int idx = static_cast<int>(i);
            int nx = fileInfo_.dimensions[0];
            int ny = fileInfo_.dimensions[1];
            int ix = idx % nx;
            int iy = (idx / nx) % ny;
            int iz = idx / (nx * ny);
            dataset.points[i].x = fileInfo_.origin[0] + ix * fileInfo_.spacing[0];
            dataset.points[i].y = fileInfo_.origin[1] + iy * fileInfo_.spacing[1];
            dataset.points[i].z = fileInfo_.origin[2] + iz * fileInfo_.spacing[2];
        }
    } else {
        if (!readPointsRange(0, fileInfo_.numPoints, dataset.points)) {
            return false;
        }
    }

    dataset.pointData.clear();
    for (const auto& name : fileInfo_.pointDataArrays) {
        DataArray arr;
        if (readPointDataArray(name, 0, fileInfo_.numPoints, arr)) {
            dataset.pointData.push_back(std::move(arr));
        }
    }

    dataset.cellData.clear();
    for (const auto& name : fileInfo_.cellDataArrays) {
        DataArray arr;
        if (readCellDataArray(name, 0, fileInfo_.numCells, arr)) {
            dataset.cellData.push_back(std::move(arr));
        }
    }

    return true;
}

VTKStreamer::VTKStreamer(VTKParser& parser) : parser_(parser) {}

bool VTKStreamer::streamPoints(PointCallback callback, ProgressCallback progress, size_t batchSize) {
    const auto& info = parser_.getFileInfo();
    size_t totalPoints = info.numPoints;
    size_t processed = 0;

    std::vector<Point3D> batch;

    while (processed < totalPoints) {
        size_t count = std::min(batchSize, totalPoints - processed);
        if (!parser_.readPointsRange(processed, count, batch)) {
            return false;
        }

        for (size_t i = 0; i < batch.size(); i++) {
            callback(processed + i, batch[i]);
        }

        processed += batch.size();

        if (progress) {
            progress(processed, totalPoints);
        }
    }

    return true;
}

bool VTKStreamer::streamCells(CellCallback callback, ProgressCallback progress, size_t batchSize) {
    const auto& info = parser_.getFileInfo();
    size_t totalCells = info.numCells;
    size_t processed = 0;

    std::vector<Cell> batch;

    while (processed < totalCells) {
        size_t count = std::min(batchSize, totalCells - processed);
        if (!parser_.readCellsRange(processed, count, batch)) {
            return false;
        }

        for (size_t i = 0; i < batch.size(); i++) {
            callback(processed + i, batch[i]);
        }

        processed += batch.size();

        if (progress) {
            progress(processed, totalCells);
        }
    }

    return true;
}

}
