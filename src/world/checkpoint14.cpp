#include "world/checkpoint14.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>

namespace cp14::world {

namespace {

Obstacle box(Vec2 center, float halfX, float halfZ, float height, MaterialId material,
             bool solid = true, bool stepable = false) {
    Obstacle o;
    o.center = center;
    o.halfX = halfX;
    o.halfZ = halfZ;
    o.height = height;
    o.material = material;
    o.solid = solid;
    o.stepable = stepable;
    return o;
}

}  // namespace

bool LevelLayout::inBounds(Vec2 p, float margin) const {
    return p.x >= minX + margin && p.x <= maxX - margin && p.z >= minZ + margin && p.z <= maxZ - margin;
}

bool LevelLayout::pointBlocked(Vec2 p, float radius, float playerHeight) const {
    if (!inBounds(p, radius)) return true;
    for (const Obstacle& o : obstacles) {
        if (!o.solid || o.stepable || o.height <= stepHeight) continue;
        const float cx = clampf(p.x, o.center.x - o.halfX, o.center.x + o.halfX);
        const float cz = clampf(p.z, o.center.z - o.halfZ, o.center.z + o.halfZ);
        const float dx = p.x - cx;
        const float dz = p.z - cz;
        if (dx * dx + dz * dz < radius * radius) return true;
    }
    (void)playerHeight;
    return false;
}

Vec2 LevelLayout::resolveCircle(Vec2 p, float radius, float playerHeight) const {
    p.x = clampf(p.x, minX + radius, maxX - radius);
    p.z = clampf(p.z, minZ + radius, maxZ - radius);
    for (int iteration = 0; iteration < 3; ++iteration) {
        for (const Obstacle& o : obstacles) {
            if (!o.solid || o.stepable || o.height <= stepHeight) continue;
            const float minCornerX = o.center.x - o.halfX;
            const float maxCornerX = o.center.x + o.halfX;
            const float minCornerZ = o.center.z - o.halfZ;
            const float maxCornerZ = o.center.z + o.halfZ;
            const float cx = clampf(p.x, minCornerX, maxCornerX);
            const float cz = clampf(p.z, minCornerZ, maxCornerZ);
            float dx = p.x - cx;
            float dz = p.z - cz;
            const float distSq = dx * dx + dz * dz;
            if (distSq >= radius * radius) continue;

            Vec2 normal{0.0f, 0.0f};
            float penetration = radius;
            if (distSq > 1e-8f) {
                const float dist = std::sqrt(distSq);
                normal = {dx / dist, dz / dist};
                penetration = radius - dist;
            } else {
                const float left = p.x - minCornerX;
                const float right = maxCornerX - p.x;
                const float top = p.z - minCornerZ;
                const float bottom = maxCornerZ - p.z;
                const float nearest = std::min(std::min(left, right), std::min(top, bottom));
                if (nearest == left) { normal = {-1.0f, 0.0f}; penetration = radius + left; }
                else if (nearest == right) { normal = {1.0f, 0.0f}; penetration = radius + right; }
                else if (nearest == top) { normal = {0.0f, -1.0f}; penetration = radius + top; }
                else { normal = {0.0f, 1.0f}; penetration = radius + bottom; }
            }
            p += normal * (penetration + 0.001f);
        }
        p.x = clampf(p.x, minX + radius, maxX - radius);
        p.z = clampf(p.z, minZ + radius, maxZ - radius);
    }
    (void)playerHeight;
    return p;
}

float LevelLayout::floorHeight(Vec2 p) const {
    float height = 0.0f;
    for (const Obstacle& o : obstacles) {
        if (!o.stepable) continue;
        if (p.x >= o.center.x - o.halfX && p.x <= o.center.x + o.halfX &&
            p.z >= o.center.z - o.halfZ && p.z <= o.center.z + o.halfZ) {
            height = std::max(height, o.height);
        }
    }
    return height;
}

bool LevelLayout::inExtractionZone(Vec2 p, float margin) const {
    return p.x >= extractionMin.x + margin && p.x <= extractionMax.x - margin &&
           p.z >= extractionMin.z + margin && p.z <= extractionMax.z - margin;
}

LevelLayout makeCheckpoint14() {
    LevelLayout level;

    level.playerStart = {0.0f, 16.5f};
    level.playerStartYaw = 0.0f;
    level.extractionMin = {-2.5f, -23.2f};
    level.extractionMax = {2.5f, -21.6f};

    level.obstacles.push_back(box({0.0f, 24.2f}, 18.3f, 0.35f, 3.2f, MaterialId::Fence));
    level.obstacles.push_back(box({-18.2f, 0.0f}, 0.35f, 24.3f, 3.2f, MaterialId::Fence));
    level.obstacles.push_back(box({18.2f, 0.0f}, 0.35f, 24.3f, 3.2f, MaterialId::Fence));
    level.obstacles.push_back(box({-10.65f, -24.2f}, 7.35f, 0.35f, 3.6f, MaterialId::Fence));
    level.obstacles.push_back(box({10.65f, -24.2f}, 7.35f, 0.35f, 3.6f, MaterialId::Fence));

    level.obstacles.push_back(box({-12.5f, -15.0f}, 4.0f, 3.6f, 4.4f, MaterialId::Office));
    level.obstacles.push_back(box({-4.0f, 4.5f}, 3.2f, 1.25f, 2.6f, MaterialId::ContainerRed));
    level.obstacles.push_back(box({5.0f, 1.2f}, 1.25f, 3.4f, 2.6f, MaterialId::ContainerBlue));
    level.obstacles.push_back(box({4.0f, -8.2f}, 3.2f, 1.25f, 2.6f, MaterialId::ContainerRed));
    level.obstacles.push_back(box({-5.0f, -9.2f}, 1.25f, 3.1f, 2.6f, MaterialId::ContainerBlue));
    level.obstacles.push_back(box({-11.0f, 0.2f}, 2.6f, 1.2f, 2.6f, MaterialId::ContainerBlue));

    level.obstacles.push_back(box({10.5f, 10.5f}, 0.55f, 0.9f, 1.95f, MaterialId::PumpRed));
    level.obstacles.push_back(box({11.0f, 4.5f}, 0.55f, 0.9f, 1.95f, MaterialId::PumpRed));
    level.obstacles.push_back(box({10.5f, -1.5f}, 0.55f, 0.9f, 1.95f, MaterialId::PumpRed));

    level.obstacles.push_back(box({0.0f, 8.5f}, 2.8f, 0.45f, 1.05f, MaterialId::Barrier));
    level.obstacles.push_back(box({0.0f, -3.2f}, 2.6f, 0.45f, 1.05f, MaterialId::Barrier));
    level.obstacles.push_back(box({8.5f, -13.5f}, 2.2f, 0.45f, 1.05f, MaterialId::Barrier));
    level.obstacles.push_back(box({-3.5f, 13.0f}, 0.45f, 2.2f, 1.05f, MaterialId::Barrier));

    level.obstacles.push_back(box({-10.5f, 8.5f}, 0.9f, 0.9f, 1.4f, MaterialId::Crate));
    level.obstacles.push_back(box({14.5f, -5.0f}, 1.0f, 1.0f, 1.3f, MaterialId::Crate));
    level.obstacles.push_back(box({-15.0f, 14.0f}, 1.0f, 0.8f, 1.2f, MaterialId::Crate));
    level.obstacles.push_back(box({13.5f, 15.5f}, 1.2f, 0.8f, 1.4f, MaterialId::Crate));

    level.obstacles.push_back(box({0.0f, -21.15f}, 7.5f, 2.15f, 0.25f, MaterialId::Dock, true, true));

    level.obstacles.push_back(box({0.0f, -24.1f}, 3.2f, 0.14f, 3.6f, MaterialId::Shutter, false, false));

    level.spawnPoints = {
        {-15.5f, 21.5f},
        {15.5f, 21.5f},
        {16.2f, 6.5f},
        {16.0f, -10.0f},
        {-16.0f, -6.0f},
    };

    level.pickupSpots = {
        {{-9.0f, 10.0f}, PickupKind::Health},
        {{9.0f, 7.5f}, PickupKind::Ammo},
        {{-7.0f, -13.5f}, PickupKind::Ammo},
        {{8.0f, -16.0f}, PickupKind::Health},
    };

    level.lights = {
        {{-8.0f, 3.2f, -12.2f}, {1.0f, 0.62f, 0.24f}, 13.0f, 2.4f},
        {{9.2f, 4.0f, 6.2f}, {1.0f, 0.66f, 0.28f}, 14.0f, 2.0f},
        {{-6.2f, 4.0f, 6.0f}, {0.95f, 0.72f, 0.4f}, 13.0f, 1.8f},
        {{0.0f, 4.4f, -16.5f}, {0.95f, 0.75f, 0.45f}, 15.0f, 2.2f},
        {{0.0f, 3.8f, -21.6f}, {1.0f, 0.16f, 0.1f}, 11.0f, 1.8f},
    };

    return level;
}

void FlowField::build(const LevelLayout& layout, Vec2 target) {
    cellSize = 1.0f;
    origin = {layout.minX, layout.minZ};
    width = static_cast<int>(std::ceil((layout.maxX - layout.minX) / cellSize));
    height = static_cast<int>(std::ceil((layout.maxZ - layout.minZ) / cellSize));
    const int count = width * height;
    distances.assign(static_cast<std::size_t>(count), std::numeric_limits<float>::infinity());
    flow.assign(static_cast<std::size_t>(count), Vec2{0.0f, 0.0f});

    const float pad = 0.5f;
    auto blocked = [&](int cx, int cz) {
        if (cx < 0 || cz < 0 || cx >= width || cz >= height) return true;
        return layout.pointBlocked(cellCenter(cx, cz), pad);
    };

    int startCx = std::clamp(static_cast<int>(std::floor((target.x - origin.x) / cellSize)), 0, width - 1);
    int startCz = std::clamp(static_cast<int>(std::floor((target.z - origin.z) / cellSize)), 0, height - 1);
    if (blocked(startCx, startCz)) {
        float best = std::numeric_limits<float>::infinity();
        int bestCx = -1;
        int bestCz = -1;
        for (int dz = -3; dz <= 3; ++dz) {
            for (int dx = -3; dx <= 3; ++dx) {
                const int cx = startCx + dx;
                const int cz = startCz + dz;
                if (blocked(cx, cz)) continue;
                const Vec2 center = cellCenter(cx, cz);
                const float d = lengthSq(center - target);
                if (d < best) { best = d; bestCx = cx; bestCz = cz; }
            }
        }
        startCx = bestCx;
        startCz = bestCz;
    }
    if (startCx < 0) return;

    const int startIndex = startCz * width + startCx;
    targetCellCenter = cellCenter(startCx, startCz);
    distances[static_cast<std::size_t>(startIndex)] = 0.0f;
    std::queue<int> queue;
    queue.push(startIndex);
    static const int kDx[8] = {1, -1, 0, 0, 1, 1, -1, -1};
    static const int kDz[8] = {0, 0, 1, -1, 1, -1, 1, -1};
    static const float kCost[8] = {1.0f, 1.0f, 1.0f, 1.0f, 1.41421356f, 1.41421356f, 1.41421356f, 1.41421356f};

    while (!queue.empty()) {
        const int current = queue.front();
        queue.pop();
        const int cx = current % width;
        const int cz = current / width;
        const float base = distances[static_cast<std::size_t>(current)];
        for (int n = 0; n < 8; ++n) {
            const int nx = cx + kDx[n];
            const int nz = cz + kDz[n];
            if (blocked(nx, nz)) continue;
            if (n >= 4 && (blocked(cx + kDx[n], cz) || blocked(cx, cz + kDz[n]))) continue;
            const int ni = nz * width + nx;
            const float candidate = base + kCost[n];
            if (candidate < distances[static_cast<std::size_t>(ni)]) {
                distances[static_cast<std::size_t>(ni)] = candidate;
                queue.push(ni);
            }
        }
    }

    for (int cz = 0; cz < height; ++cz) {
        for (int cx = 0; cx < width; ++cx) {
            const int index = cz * width + cx;
            if (!std::isfinite(distances[static_cast<std::size_t>(index)])) continue;
            float best = distances[static_cast<std::size_t>(index)];
            Vec2 bestDir{0.0f, 0.0f};
            for (int n = 0; n < 8; ++n) {
                const int nx = cx + kDx[n];
                const int nz = cz + kDz[n];
                if (nx < 0 || nz < 0 || nx >= width || nz >= height) continue;
                const int ni = nz * width + nx;
                const float nd = distances[static_cast<std::size_t>(ni)];
                if (!std::isfinite(nd)) continue;
                const float candidate = nd + kCost[n];
                if (candidate + 1e-4f < best) {
                    best = candidate;
                    bestDir = normalized(cellCenter(nx, nz) - cellCenter(cx, cz));
                }
            }
            flow[static_cast<std::size_t>(index)] = bestDir;
        }
    }
}

int FlowField::cellIndex(Vec2 point) const {
    if (width <= 0 || height <= 0) return -1;
    const int cx = static_cast<int>(std::floor((point.x - origin.x) / cellSize));
    const int cz = static_cast<int>(std::floor((point.z - origin.z) / cellSize));
    if (cx < 0 || cz < 0 || cx >= width || cz >= height) return -1;
    return cz * width + cx;
}

Vec2 FlowField::cellCenter(int cx, int cz) const {
    return {origin.x + (static_cast<float>(cx) + 0.5f) * cellSize,
            origin.z + (static_cast<float>(cz) + 0.5f) * cellSize};
}

bool FlowField::cellBlocked(const LevelLayout&, int cx, int cz) const {
    return cx < 0 || cz < 0 || cx >= width || cz >= height;
}

bool FlowField::blockedAt(Vec2 point) const {
    const int index = cellIndex(point);
    if (index < 0) return true;
    return !std::isfinite(distances[static_cast<std::size_t>(index)]);
}

bool FlowField::reachable(Vec2 point) const {
    const int index = cellIndex(point);
    if (index < 0) return false;
    return std::isfinite(distances[static_cast<std::size_t>(index)]);
}

float FlowField::distanceAt(Vec2 point) const {
    const int index = cellIndex(point);
    if (index < 0) return std::numeric_limits<float>::infinity();
    return distances[static_cast<std::size_t>(index)];
}

Vec2 FlowField::sampleDirection(Vec2 point) const {
    const int index = cellIndex(point);
    if (index < 0) return {0.0f, 0.0f};
    const Vec2 direct = flow[static_cast<std::size_t>(index)];
    if (lengthSq(direct) > 0.01f) return direct;

    if (!std::isfinite(distances[static_cast<std::size_t>(index)])) {
        const int cx = index % width;
        const int cz = index / width;
        float best = std::numeric_limits<float>::infinity();
        Vec2 bestDir{0.0f, 0.0f};
        for (int dz = -1; dz <= 1; ++dz) {
            for (int dx = -1; dx <= 1; ++dx) {
                const int nx = cx + dx;
                const int nz = cz + dz;
                if (nx < 0 || nz < 0 || nx >= width || nz >= height) continue;
                const int ni = nz * width + nx;
                const float d = distances[static_cast<std::size_t>(ni)];
                if (std::isfinite(d) && d < best) {
                    best = d;
                    bestDir = normalized(cellCenter(nx, nz) - point);
                }
            }
        }
        return bestDir;
    }
    return {0.0f, 0.0f};
}

}  // namespace cp14::world
