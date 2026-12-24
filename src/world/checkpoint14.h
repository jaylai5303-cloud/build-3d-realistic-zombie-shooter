#pragma once

#include "game/types.h"

#include <vector>

namespace cp14::world {

enum class MaterialId : int {
    Asphalt = 0,
    Concrete,
    Office,
    ContainerRed,
    ContainerBlue,
    Barrier,
    PumpRed,
    Dock,
    Shutter,
    Crate,
    Fence,
    DarkMetal,
    LightPole,
    Count,
};

struct Obstacle {
    Vec2 center{};
    float halfX = 0.5f;
    float halfZ = 0.5f;
    float height = 1.0f;
    MaterialId material = MaterialId::Concrete;
    bool solid = true;
    bool stepable = false;
};

struct LightDef {
    Vec3 position{};
    Vec3 color{1.0f, 0.65f, 0.3f};
    float range = 10.0f;
    float intensity = 1.0f;
};

struct PickupSpot {
    Vec2 position{};
    PickupKind kind = PickupKind::Health;
};

struct LevelLayout {
    float minX = -18.0f;
    float maxX = 18.0f;
    float minZ = -24.0f;
    float maxZ = 24.0f;
    Vec2 playerStart{0.0f, 16.5f};
    float playerStartYaw = 0.0f;
    Vec2 extractionMin{-2.5f, -23.2f};
    Vec2 extractionMax{2.5f, -21.6f};
    float stepHeight = 0.3f;

    std::vector<Obstacle> obstacles;
    std::vector<Vec2> spawnPoints;
    std::vector<PickupSpot> pickupSpots;
    std::vector<LightDef> lights;

    bool inBounds(Vec2 p, float margin = 0.0f) const;
    bool pointBlocked(Vec2 p, float radius, float playerHeight = 1.7f) const;
    Vec2 resolveCircle(Vec2 p, float radius, float playerHeight = 1.7f) const;
    float floorHeight(Vec2 p) const;
    bool inExtractionZone(Vec2 p, float margin = 0.0f) const;
};

LevelLayout makeCheckpoint14();

class FlowField {
public:
    void build(const LevelLayout& layout, Vec2 target);
    bool reachable(Vec2 point) const;
    float distanceAt(Vec2 point) const;
    Vec2 sampleDirection(Vec2 point) const;
    bool blockedAt(Vec2 point) const;

    int width = 0;
    int height = 0;
    float cellSize = 1.0f;
    Vec2 origin{};
    Vec2 targetCellCenter{};
    std::vector<float> distances;
    std::vector<Vec2> flow;

private:
    int cellIndex(Vec2 point) const;
    Vec2 cellCenter(int cx, int cz) const;
    bool cellBlocked(const LevelLayout& layout, int cx, int cz) const;
};

}  // namespace cp14::world
