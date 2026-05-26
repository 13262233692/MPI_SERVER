#include "spatial_index.h"
#include "logger.h"
#include <algorithm>
#include <cstring>

namespace vtkpp {

Octree::Octree(const BoundingBox& bounds, size_t maxDepth, size_t maxPointsPerNode)
    : maxDepth_(maxDepth)
    , maxPointsPerNode_(maxPointsPerNode)
    , totalPoints_(0)
    , totalCells_(0)
{
    root_ = std::make_unique<Node>(bounds);
}

void Octree::clear() {
    root_ = std::make_unique<Node>(root_->bounds);
    totalPoints_ = 0;
    totalCells_ = 0;
}

int Octree::getOctant(const Node* node, const Point3D& p) {
    const Point3D& center = node->bounds.center();
    int octant = 0;
    if (p.x >= center.x) octant |= 1;
    if (p.y >= center.y) octant |= 2;
    if (p.z >= center.z) octant |= 4;
    return octant;
}

BoundingBox Octree::getChildBounds(const Node* node, int octant) {
    const Point3D& min = node->bounds.min;
    const Point3D& max = node->bounds.max;
    const Point3D& center = node->bounds.center();

    Point3D childMin, childMax;

    childMin.x = (octant & 1) ? center.x : min.x;
    childMax.x = (octant & 1) ? max.x : center.x;
    childMin.y = (octant & 2) ? center.y : min.y;
    childMax.y = (octant & 2) ? max.y : center.y;
    childMin.z = (octant & 4) ? center.z : min.z;
    childMax.z = (octant & 4) ? max.z : center.z;

    return BoundingBox(childMin, childMax);
}

void Octree::splitNode(Node* node, size_t currentDepth) {
    if (currentDepth >= maxDepth_) return;

    for (int i = 0; i < 8; i++) {
        node->children[i] = std::make_unique<Node>(getChildBounds(node, i));
    }

    for (size_t pointIdx : node->pointIndices) {
        int octant = getOctant(node, node->bounds.center());
        node->children[octant]->pointIndices.push_back(pointIdx);
    }

    node->pointIndices.clear();
    node->pointIndices.shrink_to_fit();
    node->isLeaf = false;
}

void Octree::insertPoint(size_t pointIdx, const Point3D& point) {
    if (!root_->bounds.contains(point)) {
        return;
    }
    insertPointRecursive(root_.get(), pointIdx, point, 0);
    totalPoints_++;
}

void Octree::insertPointRecursive(Node* node, size_t pointIdx, const Point3D& point, size_t currentDepth) {
    if (node->isLeaf) {
        if (node->pointIndices.size() < maxPointsPerNode_ || currentDepth >= maxDepth_) {
            node->pointIndices.push_back(pointIdx);
        } else {
            splitNode(node, currentDepth);
            int octant = getOctant(node, point);
            insertPointRecursive(node->children[octant].get(), pointIdx, point, currentDepth + 1);
        }
    } else {
        int octant = getOctant(node, point);
        insertPointRecursive(node->children[octant].get(), pointIdx, point, currentDepth + 1);
    }
}

void Octree::insertCell(size_t cellIdx, const BoundingBox& cellBounds) {
    if (!root_->bounds.intersects(cellBounds)) {
        return;
    }
    insertCellRecursive(root_.get(), cellIdx, cellBounds, 0);
    totalCells_++;
}

void Octree::insertCellRecursive(Node* node, size_t cellIdx, const BoundingBox& cellBounds, size_t currentDepth) {
    if (currentDepth >= maxDepth_ || node->isLeaf) {
        node->cellIndices.push_back(cellIdx);
        return;
    }

    for (int i = 0; i < 8; i++) {
        if (node->children[i] && node->children[i]->bounds.intersects(cellBounds)) {
            insertCellRecursive(node->children[i].get(), cellIdx, cellBounds, currentDepth + 1);
        }
    }
}

void Octree::build() {
    LOG_INFO << "Octree built with " << totalPoints_ << " points and " << totalCells_ << " cells";
}

double Octree::distanceToBoxSquared(const Point3D& p, const BoundingBox& box) {
    double dx = std::max({box.min.x - p.x, 0.0, p.x - box.max.x});
    double dy = std::max({box.min.y - p.y, 0.0, p.y - box.max.y});
    double dz = std::max({box.min.z - p.z, 0.0, p.z - box.max.z});
    return dx * dx + dy * dy + dz * dz;
}

bool Octree::findNearestPoint(const Point3D& query, NearestResult& result, double maxDist) const {
    if (totalPoints_ == 0) return false;

    result.index = 0;
    result.distanceSquared = maxDist > 0 ? maxDist * maxDist : 1e30;

    findNearestRecursive(root_.get(), query, result, result.distanceSquared);

    return result.distanceSquared < 1e30;
}

void Octree::findNearestRecursive(const Node* node, const Point3D& query, 
                                  NearestResult& best, double maxDistSq) const {
    if (!node) return;

    if (!node->isLeaf) {
        int octant = getOctant(node, query);
        findNearestRecursive(node->children[octant].get(), query, best, maxDistSq);

        for (int i = 0; i < 8; i++) {
            if (i == octant) continue;
            if (!node->children[i]) continue;

            double distToBox = distanceToBoxSquared(query, node->children[i]->bounds);
            if (distToBox < best.distanceSquared) {
                findNearestRecursive(node->children[i].get(), query, best, maxDistSq);
            }
        }
    } else {
        for (size_t idx : node->pointIndices) {
            Point3D diff = query - root_->bounds.min;
            double distSq = diff.lengthSquared();
            if (distSq < best.distanceSquared) {
                best.index = idx;
                best.distanceSquared = distSq;
            }
        }
    }
}

void Octree::findPointsInRadius(const Point3D& query, double radius, 
                                std::vector<NearestResult>& results) const {
    double radiusSq = radius * radius;
    findPointsInRadiusRecursive(root_.get(), query, radiusSq, results);
}

void Octree::findPointsInRadiusRecursive(const Node* node, const Point3D& query, 
                                         double radiusSq, std::vector<NearestResult>& results) const {
    if (!node) return;

    double distToBox = distanceToBoxSquared(query, node->bounds);
    if (distToBox > radiusSq) return;

    if (node->isLeaf) {
        for (size_t idx : node->pointIndices) {
            Point3D diff = query - root_->bounds.min;
            double distSq = diff.lengthSquared();
            if (distSq <= radiusSq) {
                NearestResult r;
                r.index = idx;
                r.distanceSquared = distSq;
                results.push_back(r);
            }
        }
    } else {
        for (int i = 0; i < 8; i++) {
            findPointsInRadiusRecursive(node->children[i].get(), query, radiusSq, results);
        }
    }
}

void Octree::findCellsContainingPoint(const Point3D& query, std::vector<size_t>& cellIndices) const {
    findCellsContainingPointRecursive(root_.get(), query, cellIndices);
}

void Octree::findCellsContainingPointRecursive(const Node* node, const Point3D& query, 
                                               std::vector<size_t>& cellIndices) const {
    if (!node) return;
    if (!node->bounds.contains(query)) return;

    for (size_t idx : node->cellIndices) {
        cellIndices.push_back(idx);
    }

    if (!node->isLeaf) {
        int octant = getOctant(node, query);
        findCellsContainingPointRecursive(node->children[octant].get(), query, cellIndices);
    }
}

void Octree::forEachLeaf(std::function<void(const Node& node)> callback) const {
    std::function<void(const Node*)> visitor = [&](const Node* node) {
        if (!node) return;
        if (node->isLeaf) {
            callback(*node);
        } else {
            for (int i = 0; i < 8; i++) {
                visitor(node->children[i].get());
            }
        }
    };
    visitor(root_.get());
}

KDTree::KDTree() 
    : points_(nullptr)
{}

void KDTree::clear() {
    root_.reset();
    points_ = nullptr;
}

void KDTree::build(const std::vector<Point3D>& points) {
    points_ = &points;
    std::vector<size_t> indices(points.size());
    for (size_t i = 0; i < indices.size(); i++) {
        indices[i] = i;
    }
    root_ = buildRecursive(indices, 0, indices.size(), 0);
}

std::unique_ptr<KDTree::KDNode> KDTree::buildRecursive(std::vector<size_t>& indices, 
                                                       size_t start, size_t end, int depth) {
    if (start >= end) return nullptr;

    int axis = depth % 3;
    size_t mid = start + (end - start) / 2;

    std::nth_element(indices.begin() + start, indices.begin() + mid, indices.begin() + end,
        [&](size_t a, size_t b) {
            const Point3D& pa = (*points_)[a];
            const Point3D& pb = (*points_)[b];
            if (axis == 0) return pa.x < pb.x;
            if (axis == 1) return pa.y < pb.y;
            return pa.z < pb.z;
        });

    auto node = std::make_unique<KDNode>(indices[mid], axis);
    node->left = buildRecursive(indices, start, mid, depth + 1);
    node->right = buildRecursive(indices, mid + 1, end, depth + 1);

    return node;
}

bool KDTree::findNearest(const Point3D& query, NearestResult& result) const {
    if (!root_) return false;

    result.distanceSquared = 1e30;
    findNearestRecursive(root_.get(), query, result);

    return result.distanceSquared < 1e30;
}

void KDTree::findNearestRecursive(const KDNode* node, const Point3D& query, NearestResult& best) const {
    if (!node) return;

    const Point3D& point = (*points_)[node->pointIdx];
    double distSq = (query - point).lengthSquared();
    if (distSq < best.distanceSquared) {
        best.index = node->pointIdx;
        best.distanceSquared = distSq;
        best.point = point;
    }

    int axis = node->axis;
    double axisDiff;
    if (axis == 0) axisDiff = query.x - point.x;
    else if (axis == 1) axisDiff = query.y - point.y;
    else axisDiff = query.z - point.z;

    const KDNode* first = (axisDiff < 0) ? node->left.get() : node->right.get();
    const KDNode* second = (axisDiff < 0) ? node->right.get() : node->left.get();

    findNearestRecursive(first, query, best);

    if (axisDiff * axisDiff < best.distanceSquared) {
        findNearestRecursive(second, query, best);
    }
}

void KDTree::findKNearest(const Point3D& query, size_t k, std::vector<NearestResult>& results) const {
    if (!root_ || k == 0) return;

    std::vector<NearestResult> pq;
    pq.reserve(k + 1);

    findKNearestRecursive(root_.get(), query, k, pq);

    std::sort(pq.begin(), pq.end(), 
        [](const NearestResult& a, const NearestResult& b) {
            return a.distanceSquared < b.distanceSquared;
        });

    results = std::move(pq);
}

void KDTree::findKNearestRecursive(const KDNode* node, const Point3D& query, size_t k,
                                   std::vector<NearestResult>& pq) const {
    if (!node) return;

    const Point3D& point = (*points_)[node->pointIdx];
    double distSq = (query - point).lengthSquared();

    if (pq.size() < k || distSq < pq.back().distanceSquared) {
        NearestResult r;
        r.index = node->pointIdx;
        r.distanceSquared = distSq;
        r.point = point;
        pq.push_back(r);

        std::sort(pq.begin(), pq.end(),
            [](const NearestResult& a, const NearestResult& b) {
                return a.distanceSquared < b.distanceSquared;
            });

        if (pq.size() > k) {
            pq.pop_back();
        }
    }

    int axis = node->axis;
    double axisDiff;
    if (axis == 0) axisDiff = query.x - point.x;
    else if (axis == 1) axisDiff = query.y - point.y;
    else axisDiff = query.z - point.z;

    const KDNode* first = (axisDiff < 0) ? node->left.get() : node->right.get();
    const KDNode* second = (axisDiff < 0) ? node->right.get() : node->left.get();

    findKNearestRecursive(first, query, k, pq);

    if (pq.size() < k || axisDiff * axisDiff < pq.back().distanceSquared) {
        findKNearestRecursive(second, query, k, pq);
    }
}

void KDTree::findInRadius(const Point3D& query, double radius, std::vector<NearestResult>& results) const {
    if (!root_) return;
    double radiusSq = radius * radius;
    findInRadiusRecursive(root_.get(), query, radiusSq, results);
}

void KDTree::findInRadiusRecursive(const KDNode* node, const Point3D& query, double radiusSq,
                                   std::vector<NearestResult>& results) const {
    if (!node) return;

    const Point3D& point = (*points_)[node->pointIdx];
    double distSq = (query - point).lengthSquared();
    if (distSq <= radiusSq) {
        NearestResult r;
        r.index = node->pointIdx;
        r.distanceSquared = distSq;
        r.point = point;
        results.push_back(r);
    }

    int axis = node->axis;
    double axisDiff;
    if (axis == 0) axisDiff = query.x - point.x;
    else if (axis == 1) axisDiff = query.y - point.y;
    else axisDiff = query.z - point.z;

    const KDNode* first = (axisDiff < 0) ? node->left.get() : node->right.get();
    const KDNode* second = (axisDiff < 0) ? node->right.get() : node->left.get();

    findInRadiusRecursive(first, query, radiusSq, results);

    if (axisDiff * axisDiff <= radiusSq) {
        findInRadiusRecursive(second, query, radiusSq, results);
    }
}

SpatialIndex::SpatialIndex(IndexType type)
    : type_(type)
    , dataset_(nullptr)
{}

SpatialIndex::~SpatialIndex() {}

void SpatialIndex::build(const DataSet& dataset) {
    clear();
    dataset_ = &dataset;

    if (type_ == KDTREE) {
        kdtree_ = std::make_unique<KDTree>();
        kdtree_->build(dataset.points);
    } else if (type_ == OCTREE) {
        kdtree_ = std::make_unique<KDTree>();
        kdtree_->build(dataset.points);
        type_ = KDTREE;
    }

    LOG_INFO << "Spatial index built with " << dataset.points.size() << " points";
}

bool SpatialIndex::findNearestPoint(const Point3D& query, size_t& pointIndex, double& distance) const {
    if (type_ == KDTREE && kdtree_) {
        KDTree::NearestResult result;
        if (kdtree_->findNearest(query, result)) {
            pointIndex = result.index;
            distance = std::sqrt(result.distanceSquared);
            return true;
        }
    } else if (type_ == OCTREE && octree_) {
        Octree::NearestResult result;
        if (octree_->findNearestPoint(query, result)) {
            pointIndex = result.index;
            distance = std::sqrt(result.distanceSquared);
            return true;
        }
    }
    return false;
}

void SpatialIndex::findNearestPoints(const Point3D& query, size_t k,
                                     std::vector<std::pair<size_t, double>>& results) const {
    results.clear();

    if (type_ == KDTREE && kdtree_) {
        std::vector<KDTree::NearestResult> kdResults;
        kdtree_->findKNearest(query, k, kdResults);
        for (const auto& r : kdResults) {
            results.emplace_back(r.index, std::sqrt(r.distanceSquared));
        }
    } else if (type_ == OCTREE && octree_) {
        LOG_WARN << "Octree K-nearest not fully implemented, using fallback";
        if (!dataset_->points.empty()) {
            std::vector<std::pair<double, size_t>> dists;
            dists.reserve(dataset_->points.size());
            for (size_t i = 0; i < dataset_->points.size(); i++) {
                double d = (query - dataset_->points[i]).lengthSquared();
                dists.emplace_back(d, i);
            }
            std::sort(dists.begin(), dists.end());
            size_t count = std::min(k, dists.size());
            for (size_t i = 0; i < count; i++) {
                results.emplace_back(dists[i].second, std::sqrt(dists[i].first));
            }
        }
    }
}

void SpatialIndex::findPointsInRadius(const Point3D& query, double radius,
                                      std::vector<std::pair<size_t, double>>& results) const {
    results.clear();

    if (type_ == KDTREE && kdtree_) {
        std::vector<KDTree::NearestResult> kdResults;
        kdtree_->findInRadius(query, radius, kdResults);
        for (const auto& r : kdResults) {
            results.emplace_back(r.index, std::sqrt(r.distanceSquared));
        }
    } else if (type_ == OCTREE && octree_) {
        std::vector<Octree::NearestResult> ocResults;
        octree_->findPointsInRadius(query, radius, ocResults);
        for (const auto& r : ocResults) {
            results.emplace_back(r.index, std::sqrt(r.distanceSquared));
        }
    }
}

bool SpatialIndex::findCellContainingPoint(const Point3D& query, size_t& cellIndex) const {
    if (type_ == OCTREE && octree_) {
        std::vector<size_t> candidates;
        octree_->findCellsContainingPoint(query, candidates);
        if (!candidates.empty()) {
            cellIndex = candidates[0];
            return true;
        }
    }
    return false;
}

void SpatialIndex::clear() {
    octree_.reset();
    kdtree_.reset();
    dataset_ = nullptr;
}

}
