#include "platform/physics.h"

#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/NarrowPhaseQuery.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <algorithm>
#include <cmath>
#include <unordered_set>
#include <vector>

namespace cp14::platform {

namespace {

constexpr JPH::ObjectLayer kStaticLayer = 0;

class StaticOnlyBroadPhase final : public JPH::BroadPhaseLayerInterface {
public:
    JPH::uint GetNumBroadPhaseLayers() const override { return 1; }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer) const override {
        return JPH::BroadPhaseLayer(0);
    }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer) const override { return "STATIC"; }
#endif
};

class OverlapCollector final : public JPH::CollideShapeCollector {
public:
    void AddHit(const JPH::CollideShapeResult& result) override {
        results.push_back(result);
    }
    std::vector<JPH::CollideShapeResult> results;
};

void ensureJoltRegistered() {
    static const bool registered = [] {
        JPH::RegisterDefaultAllocator();
        JPH::Factory::sInstance = new JPH::Factory();
        JPH::RegisterTypes();
        return true;
    }();
    (void)registered;
}

JPH::RefConst<JPH::Shape> makeCapsule(float halfHeight) {
    JPH::CapsuleShapeSettings settings(halfHeight, kPlayerRadius);
    auto result = settings.Create();
    return result.Get();
}

}  // namespace

struct PhysicsWorld::Impl {
    world::LevelLayout layout;
    StaticOnlyBroadPhase broadPhase;
    JPH::PhysicsSystem physicsSystem;
    JPH::RefConst<JPH::Shape> standingCapsule;
    JPH::RefConst<JPH::Shape> crouchCapsule;
    std::vector<JPH::BodyID> bodyIds;
    std::unordered_set<std::uint32_t> stepableBodyIds;

    explicit Impl(const world::LevelLayout& source) : layout(source) {
        ensureJoltRegistered();
        standingCapsule = makeCapsule(0.5f);
        crouchCapsule = makeCapsule(0.25f);

        physicsSystem.Init(256, 0, 512, 512, broadPhase,
                           JPH::ObjectVsBroadPhaseLayerFilter(), JPH::ObjectLayerPairFilter());

        JPH::BodyInterface& bodies = physicsSystem.GetBodyInterface();

        JPH::BoxShapeSettings groundSettings(JPH::Vec3(40.0f, 0.5f, 40.0f), 0.01f);
        auto groundShape = groundSettings.Create();
        JPH::BodyCreationSettings groundBody(groundShape.Get(), JPH::RVec3(0.0f, -0.5f, 0.0f),
                                             JPH::Quat::sIdentity(), JPH::EMotionType::Static,
                                             kStaticLayer);
        groundBody.mUserData = 0xFFFFFFFFu;
        bodyIds.push_back(bodies.CreateAndAddBody(groundBody, JPH::EActivation::DontActivate));

        for (std::size_t i = 0; i < layout.obstacles.size(); ++i) {
            const world::Obstacle& obstacle = layout.obstacles[i];
            if (!obstacle.solid) continue;
            JPH::BoxShapeSettings settings(
                JPH::Vec3(obstacle.halfX, obstacle.height * 0.5f, obstacle.halfZ), 0.02f);
            auto shapeResult = settings.Create();
            if (shapeResult.IsValid() == false) continue;
            JPH::BodyCreationSettings body(
                shapeResult.Get(),
                JPH::RVec3(obstacle.center.x, obstacle.height * 0.5f, obstacle.center.z),
                JPH::Quat::sIdentity(), JPH::EMotionType::Static, kStaticLayer);
            body.mUserData = static_cast<JPH::uint64>(i);
            body.mFriction = 0.85f;
            const JPH::BodyID id = bodies.CreateAndAddBody(body, JPH::EActivation::DontActivate);
            bodyIds.push_back(id);
            if (obstacle.stepable) {
                stepableBodyIds.insert(id.GetIndexAndSequenceNumber());
            }
        }
    }

    ~Impl() {
        JPH::BodyInterface& bodies = physicsSystem.GetBodyInterface();
        for (const JPH::BodyID& id : bodyIds) {
            bodies.RemoveBody(id);
            bodies.DestroyBody(id);
        }
    }

    bool isStepable(const JPH::BodyID& id) const {
        return stepableBodyIds.find(id.GetIndexAndSequenceNumber()) != stepableBodyIds.end();
    }
};

PhysicsWorld::PhysicsWorld(const world::LevelLayout& layout)
    : impl_(std::make_unique<Impl>(layout)) {}

PhysicsWorld::~PhysicsWorld() = default;

float PhysicsWorld::groundHeight(Vec2 position, bool) const {
    const JPH::RRayCast ray(JPH::RVec3(position.x, 5.0f, position.z),
                            JPH::Vec3(0.0f, -7.0f, 0.0f));
    JPH::RayCastResult hit;
    if (!impl_->physicsSystem.GetNarrowPhaseQuery().CastRay(ray, hit)) return 0.0f;
    const float y = 5.0f - 7.0f * hit.mFraction;
    return std::max(0.0f, y);
}

RayHit PhysicsWorld::raycast(Vec3 origin, Vec3 direction, float maxDistance) const {
    RayHit output;
    const Vec3 dir = normalized(direction);
    if (maxDistance <= 0.0f || lengthSq(dir) < 0.5f) return output;

    const JPH::RRayCast ray(
        JPH::RVec3(origin.x, origin.y, origin.z),
        JPH::Vec3(dir.x * maxDistance, dir.y * maxDistance, dir.z * maxDistance));
    JPH::RayCastResult hit;
    if (!impl_->physicsSystem.GetNarrowPhaseQuery().CastRay(ray, hit)) return output;

    const float distance = maxDistance * hit.mFraction;
    output.hit = true;
    output.distance = distance;
    output.point = origin + dir * distance;

    JPH::BodyLockRead lock(impl_->physicsSystem.GetBodyLockInterface(), hit.mBodyID);
    if (lock.Succeeded()) {
        const JPH::Body& body = lock.GetBody();
        const JPH::Vec3 normal = body.GetWorldSpaceSurfaceNormal(
            hit.mSubShapeID2, ray.GetPointOnRay(hit.mFraction));
        output.normal = {normal.GetX(), normal.GetY(), normal.GetZ()};
    }
    return output;
}

Vec2 PhysicsWorld::moveCharacter(Vec2 position, Vec2 velocity, float dt, bool crouching) {
    const float radius = kPlayerRadius;
    const float halfHeight = crouching ? 0.25f : 0.5f;
    const float ground = groundHeight(position, crouching);
    Vec2 target{position.x + velocity.x * dt, position.z + velocity.z * dt};

    const JPH::Shape* capsule = crouching ? impl_->crouchCapsule.GetPtr() : impl_->standingCapsule.GetPtr();
    const JPH::NarrowPhaseQuery& query = impl_->physicsSystem.GetNarrowPhaseQuery();
    JPH::CollideShapeSettings settings;
    settings.mMaxSeparationDistance = 0.0f;
    settings.mActiveEdgeMovementDirection = JPH::Vec3(velocity.x, 0.0f, velocity.z);

    for (int iteration = 0; iteration < 5; ++iteration) {
        OverlapCollector collector;
        const JPH::RMat44 transform = JPH::RMat44::sTranslation(
            JPH::RVec3(target.x, ground + halfHeight + radius + 0.035f, target.z));
        query.CollideShape(capsule, JPH::Vec3::sReplicate(1.0f), transform, settings,
                           JPH::RVec3::sZero(), collector);

        bool resolved = false;
        for (const JPH::CollideShapeResult& hit : collector.results) {
            if (impl_->isStepable(hit.mBodyID2)) continue;
            if (hit.mPenetrationDepth <= 0.0f) continue;
            const float ax = hit.mPenetrationAxis.GetX();
            const float az = hit.mPenetrationAxis.GetZ();
            const float horizontal = std::sqrt(ax * ax + az * az);
            if (horizontal < 1e-4f) continue;
            const float push = (hit.mPenetrationDepth + 0.002f) / horizontal;
            target.x -= ax * push;
            target.z -= az * push;
            resolved = true;
        }
        if (!resolved) break;
    }

    target.x = clampf(target.x, impl_->layout.minX + radius, impl_->layout.maxX - radius);
    target.z = clampf(target.z, impl_->layout.minZ + radius, impl_->layout.maxZ - radius);
    return target;
}

}  // namespace cp14::platform
