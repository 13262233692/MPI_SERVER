#include "interpolator.h"
#include "vtk_parser.h"
#include "logger.h"
#include "config.h"
#include <cmath>
#include <algorithm>

namespace vtkpp {

Interpolator::Interpolator()
    : dataset_(nullptr)
    , spatialIndex_(nullptr)
    , method_(INVERSE_DISTANCE_WEIGHTING)
    , idwPower_(2.0)
    , idwNeighbors_(12)
{}

Interpolator::~Interpolator() {}

void Interpolator::setDataSet(const DataSet* dataset) {
    dataset_ = dataset;
}

void Interpolator::setSpatialIndex(const SpatialIndex* index) {
    spatialIndex_ = index;
}

bool Interpolator::interpolate(const Point3D& point, const std::string& fieldName, double& value) const {
    return interpolateComponent(point, fieldName, 0, value);
}

bool Interpolator::interpolateComponent(const Point3D& point, const std::string& fieldName,
                                        size_t component, double& value) const {
    if (!dataset_) {
        LOG_ERROR << "No dataset set for interpolator";
        return false;
    }

    const DataArray* array = dataset_->findPointData(fieldName);
    if (!array) {
        array = dataset_->findCellData(fieldName);
        if (!array) {
            LOG_ERROR << "Field not found: " << fieldName;
            return false;
        }
    }

    if (component >= array->numComponents) {
        LOG_ERROR << "Component index out of range: " << component;
        return false;
    }

    switch (method_) {
        case NEAREST_NEIGHBOR:
            return nearestNeighbor(point, array, component, value);
        case LINEAR:
            return linearInterpolation(point, array, component, value);
        case BARYCENTRIC:
            return barycentricInterpolation(point, array, component, value);
        case INVERSE_DISTANCE_WEIGHTING:
            return inverseDistanceWeighting(point, array, component, value);
        default:
            return inverseDistanceWeighting(point, array, component, value);
    }
}

bool Interpolator::interpolateVector(const Point3D& point, const std::string& fieldName,
                                     std::vector<double>& values) const {
    if (!dataset_) return false;

    const DataArray* array = dataset_->findPointData(fieldName);
    if (!array) {
        array = dataset_->findCellData(fieldName);
        if (!array) return false;
    }

    values.resize(array->numComponents);
    for (size_t i = 0; i < array->numComponents; i++) {
        if (!interpolateComponent(point, fieldName, i, values[i])) {
            return false;
        }
    }
    return true;
}

bool Interpolator::nearestNeighbor(const Point3D& point, const DataArray* array,
                                   size_t component, double& value) const {
    if (!spatialIndex_) {
        LOG_ERROR << "No spatial index for nearest neighbor";
        return false;
    }

    size_t pointIdx;
    double distance;
    if (!spatialIndex_->findNearestPoint(point, pointIdx, distance)) {
        return false;
    }

    value = array->getAsDouble(pointIdx, component);
    return true;
}

bool Interpolator::linearInterpolation(const Point3D& point, const DataArray* array,
                                       size_t component, double& value) const {
    if (!spatialIndex_ || dataset_->cells.empty()) {
        return inverseDistanceWeighting(point, array, component, value);
    }

    size_t cellIdx;
    if (spatialIndex_->findCellContainingPoint(point, cellIdx)) {
        const Cell& cell = dataset_->cells[cellIdx];
        if (cell.type == Cell::TETRA) {
            return interpolateTetrahedron(point, cell, array, component, value);
        } else if (cell.type == Cell::HEXAHEDRON) {
            return interpolateHexahedron(point, cell, array, component, value);
        }
    }

    return inverseDistanceWeighting(point, array, component, value);
}

bool Interpolator::barycentricInterpolation(const Point3D& point, const DataArray* array,
                                            size_t component, double& value) const {
    return linearInterpolation(point, array, component, value);
}

bool Interpolator::inverseDistanceWeighting(const Point3D& point, const DataArray* array,
                                            size_t component, double& value) const {
    if (!spatialIndex_) {
        LOG_ERROR << "No spatial index for IDW interpolation";
        return false;
    }

    std::vector<std::pair<size_t, double>> neighbors;
    spatialIndex_->findNearestPoints(point, idwNeighbors_, neighbors);

    if (neighbors.empty()) {
        return false;
    }

    if (neighbors.size() == 1 || neighbors[0].second < 1e-10) {
        value = array->getAsDouble(neighbors[0].first, component);
        return true;
    }

    double weightSum = 0.0;
    double valueSum = 0.0;

    for (const auto& neighbor : neighbors) {
        size_t idx = neighbor.first;
        double dist = neighbor.second;

        double weight = 1.0 / std::pow(dist, idwPower_);
        weightSum += weight;
        valueSum += weight * array->getAsDouble(idx, component);
    }

    if (weightSum > 0) {
        value = valueSum / weightSum;
        return true;
    }

    return false;
}

double Interpolator::calcTetrahedronVolume(const Point3D& p0, const Point3D& p1,
                                           const Point3D& p2, const Point3D& p3) {
    Point3D v1 = p1 - p0;
    Point3D v2 = p2 - p0;
    Point3D v3 = p3 - p0;

    Point3D cross(
        v1.y * v2.z - v1.z * v2.y,
        v1.z * v2.x - v1.x * v2.z,
        v1.x * v2.y - v1.y * v2.x
    );

    double dot = cross.x * v3.x + cross.y * v3.y + cross.z * v3.z;
    return std::abs(dot) / 6.0;
}

bool Interpolator::pointInTetrahedron(const Point3D& p, const Point3D& p0,
                                      const Point3D& p1, const Point3D& p2,
                                      const Point3D& p3) {
    double volTotal = calcTetrahedronVolume(p0, p1, p2, p3);
    if (volTotal < 1e-10) return false;

    double vol1 = calcTetrahedronVolume(p, p1, p2, p3);
    double vol2 = calcTetrahedronVolume(p0, p, p2, p3);
    double vol3 = calcTetrahedronVolume(p0, p1, p, p3);
    double vol4 = calcTetrahedronVolume(p0, p1, p2, p);

    double sum = vol1 + vol2 + vol3 + vol4;
    return std::abs(sum - volTotal) < 1e-6 * volTotal;
}

bool Interpolator::pointInHexahedron(const Point3D& p, const std::vector<Point3D>& verts) {
    if (verts.size() != 8) return false;

    double minX = verts[0].x, maxX = verts[0].x;
    double minY = verts[0].y, maxY = verts[0].y;
    double minZ = verts[0].z, maxZ = verts[0].z;

    for (const auto& v : verts) {
        minX = std::min(minX, v.x);
        maxX = std::max(maxX, v.x);
        minY = std::min(minY, v.y);
        maxY = std::max(maxY, v.y);
        minZ = std::min(minZ, v.z);
        maxZ = std::max(maxZ, v.z);
    }

    return p.x >= minX && p.x <= maxX &&
           p.y >= minY && p.y <= maxY &&
           p.z >= minZ && p.z <= maxZ;
}

bool Interpolator::interpolateTetrahedron(const Point3D& point, const Cell& cell,
                                          const DataArray* array, size_t component,
                                          double& value) const {
    if (cell.pointIds.size() != 4 || cell.type != Cell::TETRA) {
        return false;
    }

    const Point3D& p0 = dataset_->points[cell.pointIds[0]];
    const Point3D& p1 = dataset_->points[cell.pointIds[1]];
    const Point3D& p2 = dataset_->points[cell.pointIds[2]];
    const Point3D& p3 = dataset_->points[cell.pointIds[3]];

    if (!pointInTetrahedron(point, p0, p1, p2, p3)) {
        return false;
    }

    double v0 = calcTetrahedronVolume(point, p1, p2, p3);
    double v1 = calcTetrahedronVolume(p0, point, p2, p3);
    double v2 = calcTetrahedronVolume(p0, p1, point, p3);
    double v3 = calcTetrahedronVolume(p0, p1, p2, point);
    double total = v0 + v1 + v2 + v3;

    if (total < 1e-10) return false;

    double w0 = v0 / total;
    double w1 = v1 / total;
    double w2 = v2 / total;
    double w3 = v3 / total;

    value = w0 * array->getAsDouble(cell.pointIds[0], component) +
            w1 * array->getAsDouble(cell.pointIds[1], component) +
            w2 * array->getAsDouble(cell.pointIds[2], component) +
            w3 * array->getAsDouble(cell.pointIds[3], component);

    return true;
}

bool Interpolator::interpolateHexahedron(const Point3D& point, const Cell& cell,
                                         const DataArray* array, size_t component,
                                         double& value) const {
    if (cell.pointIds.size() != 8) {
        return false;
    }

    std::vector<Point3D> verts;
    for (size_t id : cell.pointIds) {
        verts.push_back(dataset_->points[id]);
    }

    if (!pointInHexahedron(point, verts)) {
        return false;
    }

    double minX = verts[0].x, maxX = verts[0].x;
    double minY = verts[0].y, maxY = verts[0].y;
    double minZ = verts[0].z, maxZ = verts[0].z;

    for (const auto& v : verts) {
        minX = std::min(minX, v.x);
        maxX = std::max(maxX, v.x);
        minY = std::min(minY, v.y);
        maxY = std::max(maxY, v.y);
        minZ = std::min(minZ, v.z);
        maxZ = std::max(maxZ, v.z);
    }

    double tx = (maxX - minX > 1e-10) ? (point.x - minX) / (maxX - minX) : 0.5;
    double ty = (maxY - minY > 1e-10) ? (point.y - minY) / (maxY - minY) : 0.5;
    double tz = (maxZ - minZ > 1e-10) ? (point.z - minZ) / (maxZ - minZ) : 0.5;

    std::vector<double> weights = {
        (1-tx) * (1-ty) * (1-tz),
        tx     * (1-ty) * (1-tz),
        tx     * ty     * (1-tz),
        (1-tx) * ty     * (1-tz),
        (1-tx) * (1-ty) * tz,
        tx     * (1-ty) * tz,
        tx     * ty     * tz,
        (1-tx) * ty     * tz
    };

    value = 0.0;
    for (size_t i = 0; i < 8; i++) {
        value += weights[i] * array->getAsDouble(cell.pointIds[i], component);
    }

    return true;
}

DataSetManager::DataSetManager()
    : maxCacheSizeMB_(1024)
    , currentCacheSizeMB_(0)
{}

DataSetManager::~DataSetManager() {}

bool DataSetManager::loadDataSet(const std::string& name, const std::string& filepath, bool fullLoad) {
    auto it = datasets_.find(name);
    if (it != datasets_.end()) {
        LOG_INFO << "Dataset already loaded: " << name;
        return true;
    }

    if (currentCacheSizeMB_ >= maxCacheSizeMB_) {
        evictLRU();
    }

    auto loaded = std::make_unique<LoadedDataSet>();
    loaded->name = name;
    loaded->filepath = filepath;
    loaded->fullyLoaded = fullLoad;

    VTKParser parser;
    if (!parser.open(filepath)) {
        LOG_ERROR << "Failed to open VTK file: " << filepath;
        return false;
    }

    if (fullLoad) {
        if (!parser.readFullDataSet(loaded->data)) {
            LOG_ERROR << "Failed to read dataset: " << filepath;
            return false;
        }

        loaded->index.build(loaded->data);
        loaded->interpolator.setDataSet(&loaded->data);
        loaded->interpolator.setSpatialIndex(&loaded->index);

        size_t pointMem = loaded->data.points.size() * sizeof(Point3D);
        size_t dataMem = 0;
        for (const auto& arr : loaded->data.pointData) {
            dataMem += arr.rawData.size();
        }
        for (const auto& arr : loaded->data.cellData) {
            dataMem += arr.rawData.size();
        }
        loaded->memoryUsage = (pointMem + dataMem) / (1024 * 1024) + 1;

        currentCacheSizeMB_ += loaded->memoryUsage;
    }

    size_t numPoints = loaded->data.points.size();
    size_t numArrays = loaded->data.pointData.size();
    
    datasets_[name] = std::move(loaded);
    lruOrder_.push_back(name);

    LOG_INFO << "Loaded dataset: " << name 
             << " (" << numPoints << " points, "
             << numArrays << " arrays)";

    return true;
}

bool DataSetManager::unloadDataSet(const std::string& name) {
    auto it = datasets_.find(name);
    if (it == datasets_.end()) {
        return false;
    }

    currentCacheSizeMB_ -= it->second->memoryUsage;
    
    it->second->data.clear();
    it->second->index.clear();
    
    datasets_.erase(it);

    auto lruIt = std::find(lruOrder_.begin(), lruOrder_.end(), name);
    if (lruIt != lruOrder_.end()) {
        lruOrder_.erase(lruIt);
    }

    LOG_INFO << "Unloaded dataset: " << name;
    return true;
}

bool DataSetManager::isLoaded(const std::string& name) const {
    return datasets_.find(name) != datasets_.end();
}

DataSetManager::LoadedDataSet* DataSetManager::getDataSet(const std::string& name) {
    auto it = datasets_.find(name);
    if (it == datasets_.end()) {
        return nullptr;
    }

    auto lruIt = std::find(lruOrder_.begin(), lruOrder_.end(), name);
    if (lruIt != lruOrder_.end()) {
        lruOrder_.erase(lruIt);
    }
    lruOrder_.push_back(name);

    return it->second.get();
}

const DataSetManager::LoadedDataSet* DataSetManager::getDataSet(const std::string& name) const {
    auto it = datasets_.find(name);
    if (it == datasets_.end()) {
        return nullptr;
    }
    return it->second.get();
}

bool DataSetManager::queryPressure(const std::string& datasetName, const Point3D& point,
                                   QueryResult& result, const std::string& fieldName) {
    result.success = false;
    result.queryPoint = point;

    LoadedDataSet* ds = getDataSet(datasetName);
    if (!ds) {
        result.errorMessage = "Dataset not found: " + datasetName;
        return false;
    }

    std::string field = fieldName.empty() ? Config::instance().getDefaultPressureField() : fieldName;

    if (!ds->interpolator.interpolate(point, field, result.value)) {
        result.errorMessage = "Failed to interpolate at query point";
        return false;
    }

    size_t nearestIdx;
    double dist;
    if (ds->index.findNearestPoint(point, nearestIdx, dist)) {
        result.nearestCellId = nearestIdx;
        result.distance = dist;
    }

    result.success = true;
    return true;
}

bool DataSetManager::batchQueryPressure(const std::string& datasetName,
                                        const std::vector<Point3D>& points,
                                        std::vector<QueryResult>& results,
                                        const std::string& fieldName) {
    results.clear();
    results.resize(points.size());

    LoadedDataSet* ds = getDataSet(datasetName);
    if (!ds) {
        for (auto& r : results) {
            r.success = false;
            r.errorMessage = "Dataset not found: " + datasetName;
        }
        return false;
    }

    std::string field = fieldName.empty() ? Config::instance().getDefaultPressureField() : fieldName;

    for (size_t i = 0; i < points.size(); i++) {
        results[i].queryPoint = points[i];
        results[i].success = ds->interpolator.interpolate(points[i], field, results[i].value);
        if (!results[i].success) {
            results[i].errorMessage = "Interpolation failed";
        }
    }

    return true;
}

void DataSetManager::evictLRU() {
    while (!lruOrder_.empty() && currentCacheSizeMB_ >= maxCacheSizeMB_) {
        std::string name = lruOrder_.front();
        unloadDataSet(name);
    }
}

void DataSetManager::clearCache() {
    for (auto& pair : datasets_) {
        pair.second->data.clear();
        pair.second->index.clear();
    }
    datasets_.clear();
    lruOrder_.clear();
    currentCacheSizeMB_ = 0;
}

std::vector<std::string> DataSetManager::getLoadedDatasets() const {
    std::vector<std::string> names;
    for (const auto& pair : datasets_) {
        names.push_back(pair.first);
    }
    return names;
}

bool Interpolator::computeGradient(const BoundingBox& region, const std::string& fieldName,
                                   GradientResult& result) const {
    result.success = false;
    result.bounds = region;
    result.numSamples = 0;
    result.gradient = Point3D(0, 0, 0);
    result.gradientMagnitude = 0;
    result.meanValue = 0;
    result.minValue = 1e30;
    result.maxValue = -1e30;
    result.valueVariance = 0;

    if (!dataset_ || !spatialIndex_) {
        result.errorMessage = "Dataset or spatial index not available";
        return false;
    }

    const DataArray* array = dataset_->findPointData(fieldName);
    if (!array) {
        array = dataset_->findCellData(fieldName);
        if (!array) {
            result.errorMessage = "Field not found: " + fieldName;
            return false;
        }
    }

    std::vector<std::pair<size_t, double>> pointsInRegion;
    spatialIndex_->findPointsInRadius(region.center(), 
        std::max({region.max.x - region.min.x, region.max.y - region.min.y, region.max.z - region.min.z}) * 0.7,
        pointsInRegion);

    if (pointsInRegion.size() < 4) {
        result.errorMessage = "Not enough points in region for gradient calculation";
        return false;
    }

    std::vector<Point3D> positions;
    std::vector<double> values;
    double sumValue = 0;
    double sumSqValue = 0;

    for (const auto& pair : pointsInRegion) {
        size_t idx = pair.first;
        const Point3D& pt = dataset_->points[idx];
        if (region.contains(pt)) {
            double val = array->getAsDouble(idx, 0);
            positions.push_back(pt);
            values.push_back(val);
            sumValue += val;
            sumSqValue += val * val;
            result.minValue = std::min(result.minValue, val);
            result.maxValue = std::max(result.maxValue, val);
        }
    }

    result.numSamples = positions.size();
    if (result.numSamples < 4) {
        result.errorMessage = "Not enough points inside bounding box";
        return false;
    }

    result.meanValue = sumValue / result.numSamples;
    result.valueVariance = (sumSqValue / result.numSamples) - (result.meanValue * result.meanValue);
    if (result.valueVariance < 0) result.valueVariance = 0;

    double sum_wx = 0, sum_wy = 0, sum_wz = 0;
    double sum_wxx = 0, sum_wxz = 0;
    double sum_wyz = 0;
    double sum_wvx = 0, sum_wvy = 0, sum_wvz = 0;

    Point3D center = region.center();

    for (size_t i = 0; i < positions.size(); i++) {
        double dx = positions[i].x - center.x;
        double dy = positions[i].y - center.y;
        double dz = positions[i].z - center.z;
        double dv = values[i] - result.meanValue;

        double dist2 = dx * dx + dy * dy + dz * dz;
        double w = 1.0 / (dist2 + 1e-10);

        sum_wx += w * dx * dx;
        sum_wy += w * dy * dy;
        sum_wz += w * dz * dz;
        sum_wxx += w * dx * dy;
        sum_wxz += w * dx * dz;
        sum_wyz += w * dy * dz;
        sum_wvx += w * dx * dv;
        sum_wvy += w * dy * dv;
        sum_wvz += w * dz * dv;
    }

    double det = sum_wx * (sum_wy * sum_wz - sum_wyz * sum_wyz) 
               - sum_wxx * (sum_wxx * sum_wz - sum_wxz * sum_wyz)
               + sum_wxz * (sum_wxx * sum_wyz - sum_wy * sum_wxz);

    if (std::abs(det) < 1e-30) {
        result.errorMessage = "Singular matrix in gradient calculation";
        return false;
    }

    double inv_det = 1.0 / det;

    double gx = inv_det * (
        sum_wvx * (sum_wy * sum_wz - sum_wyz * sum_wyz)
        - sum_wvy * (sum_wxx * sum_wz - sum_wxz * sum_wyz)
        + sum_wvz * (sum_wxx * sum_wyz - sum_wy * sum_wxz)
    );

    double gy = inv_det * (
        sum_wx * (sum_wvy * sum_wz - sum_wvz * sum_wyz)
        - sum_wxx * (sum_wvx * sum_wz - sum_wvz * sum_wxz)
        + sum_wxz * (sum_wvx * sum_wyz - sum_wvy * sum_wxz)
    );

    double gz = inv_det * (
        sum_wx * (sum_wy * sum_wvz - sum_wvy * sum_wyz)
        - sum_wxx * (sum_wxx * sum_wvz - sum_wvx * sum_wyz)
        + sum_wvx * (sum_wxx * sum_wyz - sum_wy * sum_wvx)
    );

    result.gradient = Point3D(gx, gy, gz);
    result.gradientMagnitude = std::sqrt(gx * gx + gy * gy + gz * gz);
    result.success = true;
    return true;
}

bool Interpolator::queryRegion(const BoundingBox& region, const std::string& fieldName,
                               RegionQueryResult& result) const {
    result.success = false;
    result.bounds = region;
    result.numPoints = 0;
    result.meanValue = 0;
    result.minValue = 1e30;
    result.maxValue = -1e30;
    result.stdDev = 0;
    result.centroid = Point3D(0, 0, 0);

    if (!dataset_) {
        result.errorMessage = "Dataset not available";
        return false;
    }

    const DataArray* array = dataset_->findPointData(fieldName);
    if (!array) {
        array = dataset_->findCellData(fieldName);
        if (!array) {
            result.errorMessage = "Field not found: " + fieldName;
            return false;
        }
    }

    double sumValue = 0;
    double sumSqValue = 0;
    double sumX = 0, sumY = 0, sumZ = 0;

    for (size_t i = 0; i < dataset_->points.size(); i++) {
        const Point3D& pt = dataset_->points[i];
        if (region.contains(pt)) {
            double val = array->getAsDouble(i, 0);
            sumValue += val;
            sumSqValue += val * val;
            sumX += pt.x;
            sumY += pt.y;
            sumZ += pt.z;
            result.minValue = std::min(result.minValue, val);
            result.maxValue = std::max(result.maxValue, val);
            result.numPoints++;
        }
    }

    if (result.numPoints == 0) {
        result.errorMessage = "No points found in bounding box";
        return false;
    }

    result.meanValue = sumValue / result.numPoints;
    double variance = (sumSqValue / result.numPoints) - (result.meanValue * result.meanValue);
    result.stdDev = std::sqrt(std::max(0.0, variance));
    result.centroid = Point3D(sumX / result.numPoints, sumY / result.numPoints, sumZ / result.numPoints);
    result.success = true;
    return true;
}

bool DataSetManager::queryRegionGradient(const std::string& datasetName,
                                         const BoundingBox& bounds,
                                         GradientResult& result,
                                         const std::string& fieldName) {
    LoadedDataSet* ds = getDataSet(datasetName);
    if (!ds) {
        result.errorMessage = "Dataset not found: " + datasetName;
        result.success = false;
        return false;
    }

    std::string field = fieldName.empty() ? Config::instance().getDefaultPressureField() : fieldName;
    return ds->interpolator.computeGradient(bounds, field, result);
}

bool DataSetManager::queryRegionStatistics(const std::string& datasetName,
                                           const BoundingBox& bounds,
                                           RegionQueryResult& result,
                                           const std::string& fieldName) {
    LoadedDataSet* ds = getDataSet(datasetName);
    if (!ds) {
        result.errorMessage = "Dataset not found: " + datasetName;
        result.success = false;
        return false;
    }

    std::string field = fieldName.empty() ? Config::instance().getDefaultPressureField() : fieldName;
    return ds->interpolator.queryRegion(bounds, field, result);
}

}
