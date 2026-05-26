#include "common.h"
#include <cmath>
#include <algorithm>

namespace vtkpp {

double Point3D::length() const {
    return std::sqrt(lengthSquared());
}

double DataArray::getAsDouble(size_t tupleIdx, size_t compIdx) const {
    size_t baseOffset = (tupleIdx * numComponents + compIdx);
    switch (dataType) {
        case INT8:
            return static_cast<double>(*reinterpret_cast<const int8_t*>(rawData.data() + baseOffset * sizeof(int8_t)));
        case UINT8:
            return static_cast<double>(*reinterpret_cast<const uint8_t*>(rawData.data() + baseOffset * sizeof(uint8_t)));
        case INT16:
            return static_cast<double>(*reinterpret_cast<const int16_t*>(rawData.data() + baseOffset * sizeof(int16_t)));
        case UINT16:
            return static_cast<double>(*reinterpret_cast<const uint16_t*>(rawData.data() + baseOffset * sizeof(uint16_t)));
        case INT32:
            return static_cast<double>(*reinterpret_cast<const int32_t*>(rawData.data() + baseOffset * sizeof(int32_t)));
        case UINT32:
            return static_cast<double>(*reinterpret_cast<const uint32_t*>(rawData.data() + baseOffset * sizeof(uint32_t)));
        case INT64:
            return static_cast<double>(*reinterpret_cast<const int64_t*>(rawData.data() + baseOffset * sizeof(int64_t)));
        case UINT64:
            return static_cast<double>(*reinterpret_cast<const uint64_t*>(rawData.data() + baseOffset * sizeof(uint64_t)));
        case FLOAT32:
            return static_cast<double>(*reinterpret_cast<const float*>(rawData.data() + baseOffset * sizeof(float)));
        case FLOAT64:
            return *reinterpret_cast<const double*>(rawData.data() + baseOffset * sizeof(double));
        default:
            return 0.0;
    }
}

BoundingBox DataSet::getBounds() const {
    if (points.empty()) {
        return BoundingBox();
    }

    Point3D minPt = points[0];
    Point3D maxPt = points[0];

    for (const auto& p : points) {
        minPt.x = std::min(minPt.x, p.x);
        minPt.y = std::min(minPt.y, p.y);
        minPt.z = std::min(minPt.z, p.z);
        maxPt.x = std::max(maxPt.x, p.x);
        maxPt.y = std::max(maxPt.y, p.y);
        maxPt.z = std::max(maxPt.z, p.z);
    }

    return BoundingBox(minPt, maxPt);
}

const DataArray* DataSet::findPointData(const std::string& name) const {
    for (const auto& arr : pointData) {
        if (arr.name == name) {
            return &arr;
        }
    }
    return nullptr;
}

const DataArray* DataSet::findCellData(const std::string& name) const {
    for (const auto& arr : cellData) {
        if (arr.name == name) {
            return &arr;
        }
    }
    return nullptr;
}

}
