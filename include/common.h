#pragma once

#include <vector>
#include <array>
#include <string>
#include <cstdint>
#include <memory>

namespace vtkpp {

struct Point3D {
    double x, y, z;

    Point3D() : x(0), y(0), z(0) {}
    Point3D(double x_, double y_, double z_) : x(x_), y(y_), z(z_) {}

    Point3D operator-(const Point3D& other) const {
        return Point3D(x - other.x, y - other.y, z - other.z);
    }

    Point3D operator+(const Point3D& other) const {
        return Point3D(x + other.x, y + other.y, z + other.z);
    }

    Point3D operator*(double s) const {
        return Point3D(x * s, y * s, z * s);
    }

    double dot(const Point3D& other) const {
        return x * other.x + y * other.y + z * other.z;
    }

    double lengthSquared() const {
        return x * x + y * y + z * z;
    }

    double length() const;
};

struct BoundingBox {
    Point3D min;
    Point3D max;

    BoundingBox() {}
    BoundingBox(const Point3D& min_, const Point3D& max_) : min(min_), max(max_) {}

    bool contains(const Point3D& p) const {
        return p.x >= min.x && p.x <= max.x &&
               p.y >= min.y && p.y <= max.y &&
               p.z >= min.z && p.z <= max.z;
    }

    Point3D center() const {
        return Point3D(
            (min.x + max.x) * 0.5,
            (min.y + max.y) * 0.5,
            (min.z + max.z) * 0.5
        );
    }

    bool intersects(const BoundingBox& other) const {
        return min.x <= other.max.x && max.x >= other.min.x &&
               min.y <= other.max.y && max.y >= other.min.y &&
               min.z <= other.max.z && max.z >= other.min.z;
    }
};

struct Cell {
    enum Type {
        TETRA = 10,
        HEXAHEDRON = 12,
        WEDGE = 13,
        PYRAMID = 14,
        QUAD = 9,
        TRIANGLE = 5,
        LINE = 3,
        VERTEX = 1
    };

    Type type;
    std::vector<uint64_t> pointIds;
};

struct DataArray {
    enum DataType {
        INT8, UINT8, INT16, UINT16, INT32, UINT32, INT64, UINT64,
        FLOAT32, FLOAT64
    };

    std::string name;
    DataType dataType;
    size_t numComponents;
    size_t numTuples;
    std::vector<uint8_t> rawData;

    void clear() {
        rawData.clear();
        rawData.shrink_to_fit();
    }

    template<typename T>
    T getValue(size_t tupleIdx, size_t compIdx = 0) const {
        size_t offset = (tupleIdx * numComponents + compIdx) * sizeof(T);
        return *reinterpret_cast<const T*>(rawData.data() + offset);
    }

    double getAsDouble(size_t tupleIdx, size_t compIdx = 0) const;
};

struct DataSet {
    enum Format {
        LEGACY_ASCII,
        LEGACY_BINARY,
        XML
    };

    enum DataSetType {
        STRUCTURED_POINTS,
        STRUCTURED_GRID,
        UNSTRUCTURED_GRID,
        POLYDATA,
        RECTILINEAR_GRID
    };

    Format format;
    DataSetType type;
    std::string version;

    std::vector<Point3D> points;
    std::vector<Cell> cells;

    std::vector<DataArray> pointData;
    std::vector<DataArray> cellData;

    int dimensions[3];
    double spacing[3];
    double origin[3];

    DataSet() {
        dimensions[0] = dimensions[1] = dimensions[2] = 0;
        spacing[0] = spacing[1] = spacing[2] = 1.0;
        origin[0] = origin[1] = origin[2] = 0.0;
    }

    void clear() {
        for (auto& arr : pointData) {
            arr.clear();
        }
        for (auto& arr : cellData) {
            arr.clear();
        }
        points.clear();
        points.shrink_to_fit();
        cells.clear();
        cells.shrink_to_fit();
        pointData.clear();
        pointData.shrink_to_fit();
        cellData.clear();
        cellData.shrink_to_fit();
    }

    BoundingBox getBounds() const;
    const DataArray* findPointData(const std::string& name) const;
    const DataArray* findCellData(const std::string& name) const;
};

struct QueryResult {
    bool success;
    double value;
    std::string errorMessage;
    Point3D queryPoint;
    size_t nearestCellId;
    double distance;
};

struct GradientResult {
    bool success;
    std::string errorMessage;
    BoundingBox bounds;
    size_t numSamples;
    Point3D gradient;
    double gradientMagnitude;
    double meanValue;
    double minValue;
    double maxValue;
    double valueVariance;
};

struct RegionQueryResult {
    bool success;
    std::string errorMessage;
    BoundingBox bounds;
    size_t numPoints;
    double meanValue;
    double minValue;
    double maxValue;
    double stdDev;
    Point3D centroid;
};

}
