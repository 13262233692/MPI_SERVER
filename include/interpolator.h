#pragma once

#include "common.h"
#include "spatial_index.h"
#include <vector>
#include <memory>

namespace vtkpp {

class Interpolator {
public:
    enum Method {
        NEAREST_NEIGHBOR,
        LINEAR,
        BARYCENTRIC,
        INVERSE_DISTANCE_WEIGHTING
    };

    Interpolator();
    ~Interpolator();

    void setDataSet(const DataSet* dataset);
    void setSpatialIndex(const SpatialIndex* index);
    void setMethod(Method method) { method_ = method; }
    Method getMethod() const { return method_; }

    void setIDWPower(double power) { idwPower_ = power; }
    double getIDWPower() const { return idwPower_; }

    void setIDWNeighbors(size_t n) { idwNeighbors_ = n; }
    size_t getIDWNeighbors() const { return idwNeighbors_; }

    bool interpolate(const Point3D& point, const std::string& fieldName, double& value) const;

    bool interpolateComponent(const Point3D& point, const std::string& fieldName, 
                              size_t component, double& value) const;

    bool interpolateVector(const Point3D& point, const std::string& fieldName, 
                           std::vector<double>& values) const;

    bool computeGradient(const BoundingBox& region, const std::string& fieldName,
                         GradientResult& result) const;

    bool queryRegion(const BoundingBox& region, const std::string& fieldName,
                     RegionQueryResult& result) const;

private:
    bool nearestNeighbor(const Point3D& point, const DataArray* array, 
                         size_t component, double& value) const;

    bool linearInterpolation(const Point3D& point, const DataArray* array, 
                             size_t component, double& value) const;

    bool barycentricInterpolation(const Point3D& point, const DataArray* array, 
                                  size_t component, double& value) const;

    bool inverseDistanceWeighting(const Point3D& point, const DataArray* array, 
                                  size_t component, double& value) const;

    bool interpolateTetrahedron(const Point3D& point, const Cell& cell, 
                                const DataArray* array, size_t component, 
                                double& value) const;

    bool interpolateHexahedron(const Point3D& point, const Cell& cell, 
                               const DataArray* array, size_t component, 
                               double& value) const;

    static double calcTetrahedronVolume(const Point3D& p0, const Point3D& p1, 
                                        const Point3D& p2, const Point3D& p3);

    static bool pointInTetrahedron(const Point3D& p, const Point3D& p0, 
                                   const Point3D& p1, const Point3D& p2, 
                                   const Point3D& p3);

    static bool pointInHexahedron(const Point3D& p, const std::vector<Point3D>& verts);

    const DataSet* dataset_;
    const SpatialIndex* spatialIndex_;
    Method method_;
    double idwPower_;
    size_t idwNeighbors_;
};

class DataSetManager {
public:
    struct LoadedDataSet {
        std::string name;
        std::string filepath;
        DataSet data;
        SpatialIndex index;
        Interpolator interpolator;
        bool fullyLoaded;
        size_t memoryUsage;
    };

    DataSetManager();
    ~DataSetManager();

    bool loadDataSet(const std::string& name, const std::string& filepath, bool fullLoad = true);

    bool unloadDataSet(const std::string& name);

    bool isLoaded(const std::string& name) const;

    LoadedDataSet* getDataSet(const std::string& name);
    const LoadedDataSet* getDataSet(const std::string& name) const;

    bool queryPressure(const std::string& datasetName, const Point3D& point, 
                       QueryResult& result, const std::string& fieldName = "");

    bool batchQueryPressure(const std::string& datasetName, 
                            const std::vector<Point3D>& points,
                            std::vector<QueryResult>& results,
                            const std::string& fieldName = "");

    bool queryRegionGradient(const std::string& datasetName,
                             const BoundingBox& bounds,
                             GradientResult& result,
                             const std::string& fieldName = "");

    bool queryRegionStatistics(const std::string& datasetName,
                               const BoundingBox& bounds,
                               RegionQueryResult& result,
                               const std::string& fieldName = "");

    void setCacheSize(size_t maxMB) { maxCacheSizeMB_ = maxMB; }
    size_t getCacheSize() const { return maxCacheSizeMB_; }

    void clearCache();

    std::vector<std::string> getLoadedDatasets() const;

private:
    void evictLRU();

    std::unordered_map<std::string, std::unique_ptr<LoadedDataSet>> datasets_;
    size_t maxCacheSizeMB_;
    size_t currentCacheSizeMB_;
    std::vector<std::string> lruOrder_;
};

}
