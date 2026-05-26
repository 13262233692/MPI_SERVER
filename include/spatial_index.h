#pragma once

#include "common.h"
#include <vector>
#include <array>
#include <memory>
#include <functional>
#include <queue>
#include <cmath>

namespace vtkpp {

class Octree {
public:
    struct Node {
        BoundingBox bounds;
        std::vector<size_t> pointIndices;
        std::vector<size_t> cellIndices;
        std::array<std::unique_ptr<Node>, 8> children;
        bool isLeaf;

        Node(const BoundingBox& b) : bounds(b), isLeaf(true) {}
    };

    struct NearestResult {
        size_t index;
        double distanceSquared;
        Point3D point;
    };

    Octree(const BoundingBox& bounds, size_t maxDepth = 12, size_t maxPointsPerNode = 100);
    ~Octree() = default;

    void insertPoint(size_t pointIdx, const Point3D& point);
    void insertCell(size_t cellIdx, const BoundingBox& cellBounds);

    void build();

    bool findNearestPoint(const Point3D& query, NearestResult& result, double maxDist = -1.0) const;

    void findPointsInRadius(const Point3D& query, double radius, std::vector<NearestResult>& results) const;

    void findCellsContainingPoint(const Point3D& query, std::vector<size_t>& cellIndices) const;

    void forEachLeaf(std::function<void(const Node& node)> callback) const;

    size_t getTotalPoints() const { return totalPoints_; }
    size_t getTotalCells() const { return totalCells_; }
    size_t getMaxDepth() const { return maxDepth_; }
    const Node* getRoot() const { return root_.get(); }

    void clear();

private:
    void splitNode(Node* node, size_t currentDepth);
    void insertPointRecursive(Node* node, size_t pointIdx, const Point3D& point, size_t currentDepth);
    void insertCellRecursive(Node* node, size_t cellIdx, const BoundingBox& cellBounds, size_t currentDepth);
    
    void findNearestRecursive(const Node* node, const Point3D& query, 
                              NearestResult& best, double maxDistSq) const;
    void findPointsInRadiusRecursive(const Node* node, const Point3D& query, double radiusSq,
                                     std::vector<NearestResult>& results) const;
    void findCellsContainingPointRecursive(const Node* node, const Point3D& query,
                                           std::vector<size_t>& cellIndices) const;

    static int getOctant(const Node* node, const Point3D& p);
    static BoundingBox getChildBounds(const Node* node, int octant);
    static double distanceToBoxSquared(const Point3D& p, const BoundingBox& box);

    std::unique_ptr<Node> root_;
    size_t maxDepth_;
    size_t maxPointsPerNode_;
    size_t totalPoints_;
    size_t totalCells_;
};

class KDTree {
public:
    struct KDNode {
        size_t pointIdx;
        int axis;
        std::unique_ptr<KDNode> left;
        std::unique_ptr<KDNode> right;

        KDNode(size_t idx, int a) : pointIdx(idx), axis(a) {}
    };

    struct NearestResult {
        size_t index;
        double distanceSquared;
        Point3D point;
    };

    KDTree();
    ~KDTree() = default;

    void build(const std::vector<Point3D>& points);
    void clear();

    bool findNearest(const Point3D& query, NearestResult& result) const;

    void findKNearest(const Point3D& query, size_t k, std::vector<NearestResult>& results) const;

    void findInRadius(const Point3D& query, double radius, std::vector<NearestResult>& results) const;

private:
    std::unique_ptr<KDNode> buildRecursive(std::vector<size_t>& indices, size_t start, size_t end, int depth);
    
    void findNearestRecursive(const KDNode* node, const Point3D& query, NearestResult& best) const;
    
    void findKNearestRecursive(const KDNode* node, const Point3D& query, size_t k,
                               std::vector<NearestResult>& pq) const;
    
    void findInRadiusRecursive(const KDNode* node, const Point3D& query, double radiusSq,
                               std::vector<NearestResult>& results) const;

    const std::vector<Point3D>* points_;
    std::unique_ptr<KDNode> root_;
};

class SpatialIndex {
public:
    enum IndexType {
        OCTREE,
        KDTREE
    };

    SpatialIndex(IndexType type = OCTREE);
    ~SpatialIndex();

    void build(const DataSet& dataset);

    bool findNearestPoint(const Point3D& query, size_t& pointIndex, double& distance) const;

    void findNearestPoints(const Point3D& query, size_t k, 
                           std::vector<std::pair<size_t, double>>& results) const;

    void findPointsInRadius(const Point3D& query, double radius,
                            std::vector<std::pair<size_t, double>>& results) const;

    bool findCellContainingPoint(const Point3D& query, size_t& cellIndex) const;

    void clear();

    IndexType getType() const { return type_; }

private:
    IndexType type_;
    std::unique_ptr<Octree> octree_;
    std::unique_ptr<KDTree> kdtree_;
    const DataSet* dataset_;
};

}
