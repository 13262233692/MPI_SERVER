#pragma once

#include "common.h"
#include <string>
#include <fstream>
#include <vector>
#include <memory>
#include <unordered_map>
#include <functional>

namespace vtkpp {

class VTKParser {
public:
    struct FileInfo {
        size_t fileSize;
        std::string version;
        DataSet::Format format;
        DataSet::DataSetType dataSetType;
        size_t numPoints;
        size_t numCells;
        size_t pointsOffset;
        size_t cellsOffset;
        size_t pointDataOffset;
        size_t cellDataOffset;
        BoundingBox bounds;
        std::vector<std::string> pointDataArrays;
        std::vector<std::string> cellDataArrays;
        int dimensions[3];
        double spacing[3];
        double origin[3];

        FileInfo() {
            dimensions[0] = dimensions[1] = dimensions[2] = 0;
            spacing[0] = spacing[1] = spacing[2] = 1.0;
            origin[0] = origin[1] = origin[2] = 0.0;
        }
    };

    VTKParser();
    ~VTKParser();

    bool open(const std::string& filepath);
    void close();

    const FileInfo& getFileInfo() const { return fileInfo_; }
    bool isOpen() const { return file_.is_open(); }

    bool readFullDataSet(DataSet& dataset);

    bool readPointsRange(size_t startIdx, size_t count, std::vector<Point3D>& points);

    bool readCellsRange(size_t startIdx, size_t count, std::vector<Cell>& cells);

    bool readPointDataArray(const std::string& name, size_t startIdx, size_t count, DataArray& array);

    bool readCellDataArray(const std::string& name, size_t startIdx, size_t count, DataArray& array);

    bool scanFile();

    size_t getChunkSize() const { return chunkSize_; }
    void setChunkSize(size_t bytes) { chunkSize_ = bytes; }

    static size_t getCellVertexCount(Cell::Type type);

private:
    bool scanLegacyBinary();
    bool scanLegacyAscii();
    bool scanXML();

    bool parseLegacyHeader();
    bool parseDataSetType(const std::string& line);

    bool readPointsBinaryLegacy(size_t startIdx, size_t count, std::vector<Point3D>& points);
    bool readCellsBinaryLegacy(size_t startIdx, size_t count, std::vector<Cell>& cells);

    size_t readLine(std::string& line);
    void skipWhitespace();
    bool expectKeyword(const std::string& keyword);

    DataArray::DataType stringToDataType(const std::string& str);
    size_t getDataTypeSize(DataArray::DataType type);

    std::ifstream file_;
    std::string filepath_;
    FileInfo fileInfo_;
    size_t chunkSize_;
    std::vector<char> readBuffer_;

    struct DataArrayInfo {
        std::string name;
        DataArray::DataType type;
        size_t numComponents;
        size_t numTuples;
        size_t offset;
        bool isPointData;
    };

    std::unordered_map<std::string, DataArrayInfo> dataArrayInfo_;

    size_t headerSize_;
};

class VTKStreamer {
public:
    using PointCallback = std::function<void(size_t idx, const Point3D& p)>;
    using CellCallback = std::function<void(size_t idx, const Cell& cell)>;
    using ProgressCallback = std::function<void(size_t processed, size_t total)>;

    VTKStreamer(VTKParser& parser);

    bool streamPoints(PointCallback callback, ProgressCallback progress = nullptr, size_t batchSize = 10000);
    bool streamCells(CellCallback callback, ProgressCallback progress = nullptr, size_t batchSize = 10000);

private:
    VTKParser& parser_;
};

}
