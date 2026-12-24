#include "render/renderer.h"
#include "cp14_shader_sources.h"

#include "raymath.h"
#include "rlgl.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>

namespace cp14::render {

namespace {

Matrix scaleMat(Vec3 s) {
    Matrix m{};
    m.m0 = s.x;
    m.m5 = s.y;
    m.m10 = s.z;
    m.m15 = 1.0f;
    return m;
}

Matrix translateMat(Vec3 t) {
    Matrix m{};
    m.m0 = m.m5 = m.m10 = m.m15 = 1.0f;
    m.m12 = t.x;
    m.m13 = t.y;
    m.m14 = t.z;
    return m;
}

// Rotation where local -Z is forward, local +Y is up (yaw positive turns right, pitch positive looks up).
Matrix basisPitch(float yaw, float pitch) {
    const float c = std::cos(yaw), s = std::sin(yaw);
    const float cp = std::cos(pitch), sp = std::sin(pitch);
    Matrix m{};
    m.m0 = c;
    m.m1 = 0.0f;
    m.m2 = s;
    m.m4 = -s * sp;
    m.m5 = cp;
    m.m6 = c * sp;
    m.m8 = -s * cp;
    m.m9 = -sp;
    m.m10 = c * cp;
    m.m15 = 1.0f;
    return m;
}

// Rotation where local +Y maps onto `up`.
Matrix basisUp(Vec3 pos, Vec3 up, Vec3 scale) {
    const Vec3 n = normalized(up);
    const Vec3 ref = std::fabs(n.y) > 0.92f ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 1.0f, 0.0f};
    const Vec3 x = normalized(Vec3{n.y * ref.z - n.z * ref.y, n.z * ref.x - n.x * ref.z, n.x * ref.y - n.y * ref.x});
    const Vec3 z{x.y * n.z - x.z * n.y, x.z * n.x - x.x * n.z, x.x * n.y - x.y * n.x};
    Matrix b{};
    b.m0 = x.x;
    b.m1 = x.y;
    b.m2 = x.z;
    b.m4 = n.x;
    b.m5 = n.y;
    b.m6 = n.z;
    b.m8 = z.x;
    b.m9 = z.y;
    b.m10 = z.z;
    b.m15 = 1.0f;
    return MatrixMultiply(scaleMat(scale), MatrixMultiply(b, translateMat(pos)));
}

Matrix trs(Vec3 pos, Vec3 scale, float yaw, float pitch) {
    return MatrixMultiply(MatrixMultiply(scaleMat(scale), basisPitch(yaw, pitch)), translateMat(pos));
}

Color tint(float r, float g, float b) {
    return Color{static_cast<unsigned char>(clampf(r, 0.0f, 1.0f) * 255.0f),
                 static_cast<unsigned char>(clampf(g, 0.0f, 1.0f) * 255.0f),
                 static_cast<unsigned char>(clampf(b, 0.0f, 1.0f) * 255.0f), 255};
}

struct Surface {
    int tex = 0;  // 0 flat, 1 asphalt, 2 concrete, 3 metal
    Color color = WHITE;
    float rough = 0.8f;
    float metal = 0.0f;
    float uvScale = 1.0f;
    Vec3 emissive{0.0f, 0.0f, 0.0f};
    float emissiveStrength = 0.0f;
    float unlit = 0.0f;
    float hitFlash = 0.0f;
};

Surface flat(Color c, float rough = 0.8f, float metal = 0.0f) {
    Surface s;
    s.tex = 0;
    s.color = c;
    s.rough = rough;
    s.metal = metal;
    return s;
}

Surface textured(int tex, Color c, float rough = 0.9f, float metal = 0.0f, float uv = 1.0f) {
    Surface s;
    s.tex = tex;
    s.color = c;
    s.rough = rough;
    s.metal = metal;
    s.uvScale = uv;
    return s;
}

Surface glowing(Color c, Vec3 emissive, float strength) {
    Surface s;
    s.tex = 0;
    s.color = c;
    s.rough = 0.4f;
    s.emissive = emissive;
    s.emissiveStrength = strength;
    return s;
}

constexpr int kShadowSize = 1024;
constexpr int kMaterialMaps = 12;

}  // namespace

struct Renderer::Impl {
    bool highQuality = true;
    bool shadowReady = false;
    bool postReady = false;
    int sceneW = 0;
    int sceneH = 0;
    int sceneFormat = RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;

    Camera3D cam{};
    float aimBlend = 0.0f;
    float flickerTime = 0.0f;

    Mesh cube{}, sphere{}, cylinder{}, plane{}, rainMesh{};
    Shader pbr{}, shadow{}, rain{}, post{};
    Material matFlat{}, matAsphalt{}, matConcrete{}, matMetal{}, shadowMat{}, rainMat{};
    bool hasTex[4] = {false, false, false, false};

    Texture2D white{};
    Texture2D pavedDiff{}, pavedNor{}, pavedRough{}, pavedAo{};
    Texture2D concreteDiff{}, concreteNor{}, concreteRough{}, concreteAo{};
    Texture2D metalDiff{}, metalNor{}, metalRough{}, metalAo{};
    Texture2D shadowDepthTex{};

    unsigned int shadowFbo = 0, shadowDepthId = 0, shadowColorId = 0;
    unsigned int sceneFbo = 0, sceneColorId = 0, sceneDepthId = 0;
    Texture2D sceneTex{};

    int locViewPos = -1, locKeyDir = -1, locKeyColor = -1, locAmbient = -1;
    int locFogColor = -1, locFogDensity = -1;
    int locLightPos = -1, locLightCol = -1, locLightCount = -1, locFlashIdx = -1;
    int locFlashDir = -1, locConeInner = -1, locConeOuter = -1, locFlashIntensity = -1;
    int locRough = -1, locMetal = -1, locEmissiveColor = -1, locEmissiveStrength = -1;
    int locUseMaps = -1, locUvScale = -1, locShadowEnabled = -1, locHitFlash = -1, locUnlit = -1;
    int locShadowLightVP = -1;

    int locRainCamPos = -1, locRainCamRight = -1, locRainTime = -1, locRainAmount = -1;

    int locPostResolution = -1, locPostTime = -1, locPostExposure = -1, locPostBloom = -1;
    int locPostGrain = -1, locPostVignette = -1, locPostDamage = -1, locPostLowHealth = -1;
    int locPostFade = -1, locPostWarm = -1;

    bool init(int width, int height, bool hq);
    void shutdown();
    void ensureSceneTargets(int w, int h);
    void destroySceneTargets();
    void destroyShadowTarget();
    void updateShadowTextureInMaterials();
    void render(const Game& game, const RenderState& rs, const Vfx& vfx);

    Material& materialFor(int tex);
    void applySurface(const Surface& s);
    void drawMesh(Mesh mesh, const Matrix& model, const Surface& s);
    void drawShadowMesh(Mesh mesh, const Matrix& model);

    void drawWorld(const Game& game, const RenderState& rs, bool shadowPass);
    void drawPickups(const Game& game, const RenderState& rs, bool shadowPass);
    void drawZombies(const Game& game, const RenderState& rs, bool shadowPass);
    void drawDecals(const Vfx& vfx);
    void drawTracers(const Vfx& vfx);
    void drawParticles(const Vfx& vfx);
    void drawViewModel(const Game& game, const RenderState& rs, Vec3 eye, float yaw, float pitch, Vec3 fwd, Vec3 right);
    void drawRain(const RenderState& rs, Vec3 eye, Vec3 right, float time);
    void drawPost(const RenderState& rs, float healthFraction);
};

Material& Renderer::Impl::materialFor(int tex) {
    switch (tex) {
        case 1:
            return hasTex[1] ? matAsphalt : matFlat;
        case 2:
            return hasTex[2] ? matConcrete : matFlat;
        case 3:
            return hasTex[3] ? matMetal : matFlat;
        default:
            return matFlat;
    }
}

void Renderer::Impl::applySurface(const Surface& s) {
    Material& mat = materialFor(s.tex);
    const float useMaps = (s.tex > 0 && hasTex[s.tex]) ? 1.0f : 0.0f;
    mat.maps[0].color = s.color;
    rlEnableShader(pbr.id);
    rlSetUniform(locRough, &s.rough, SHADER_UNIFORM_FLOAT, 1);
    rlSetUniform(locMetal, &s.metal, SHADER_UNIFORM_FLOAT, 1);
    const float e[3] = {s.emissive.x, s.emissive.y, s.emissive.z};
    rlSetUniform(locEmissiveColor, e, SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(locEmissiveStrength, &s.emissiveStrength, SHADER_UNIFORM_FLOAT, 1);
    rlSetUniform(locUseMaps, &useMaps, SHADER_UNIFORM_FLOAT, 1);
    rlSetUniform(locUvScale, &s.uvScale, SHADER_UNIFORM_FLOAT, 1);
    rlSetUniform(locUnlit, &s.unlit, SHADER_UNIFORM_FLOAT, 1);
    rlSetUniform(locHitFlash, &s.hitFlash, SHADER_UNIFORM_FLOAT, 1);
}

void Renderer::Impl::drawMesh(Mesh mesh, const Matrix& model, const Surface& s) {
    applySurface(s);
    DrawMesh(mesh, materialFor(s.tex), model);
}

void Renderer::Impl::drawShadowMesh(Mesh mesh, const Matrix& model) {
    DrawMesh(mesh, shadowMat, model);
}

void Renderer::Impl::updateShadowTextureInMaterials() {
    Material* mats[] = {&matFlat, &matAsphalt, &matConcrete, &matMetal};
    for (Material* m : mats) {
        if (m->maps != nullptr) m->maps[5].texture = shadowDepthTex;
    }
}

void Renderer::Impl::destroyShadowTarget() {
    if (shadowFbo != 0) rlUnloadFramebuffer(shadowFbo);
    if (shadowColorId != 0) rlUnloadTexture(shadowColorId);
    if (shadowDepthId != 0) rlUnloadTexture(shadowDepthId);
    shadowFbo = shadowColorId = shadowDepthId = 0;
    shadowReady = false;
}

void Renderer::Impl::destroySceneTargets() {
    if (sceneFbo != 0) rlUnloadFramebuffer(sceneFbo);
    if (sceneColorId != 0) rlUnloadTexture(sceneColorId);
    if (sceneDepthId != 0) rlUnloadTexture(sceneDepthId);
    sceneFbo = sceneColorId = sceneDepthId = 0;
    sceneW = sceneH = 0;
    postReady = false;
}

bool Renderer::Impl::init(int width, int height, bool hq) {
    highQuality = hq;

    cube = GenMeshCube(1.0f, 1.0f, 1.0f);
    sphere = GenMeshSphere(0.5f, 12, 10);
    cylinder = GenMeshCylinder(0.5f, 1.0f, 10);
    plane = GenMeshPlane(1.0f, 1.0f, 1, 1);

    Image whiteImg = GenImageColor(1, 1, WHITE);
    white = LoadTextureFromImage(whiteImg);
    UnloadImage(whiteImg);
    SetTextureFilter(white, TEXTURE_FILTER_POINT);

    pbr = LoadShaderFromMemory(kShader_PBR_VS, kShader_PBR_FS);
    shadow = LoadShaderFromMemory(kShader_SHADOW_VS, kShader_SHADOW_FS);
    rain = LoadShaderFromMemory(kShader_RAIN_VS, kShader_RAIN_FS);
    post = LoadShaderFromMemory(kShader_POST_VS, kShader_POST_FS);
    if (!IsShaderValid(pbr) || !IsShaderValid(shadow) || !IsShaderValid(rain) || !IsShaderValid(post)) {
        TraceLog(LOG_ERROR, "CP14: shader compilation failed");
        return false;
    }

    pbr.locs[SHADER_LOC_MAP_DIFFUSE + 3] = GetShaderLocation(pbr, "texture3");
    pbr.locs[SHADER_LOC_MAP_DIFFUSE + 4] = GetShaderLocation(pbr, "texture4");
    pbr.locs[SHADER_LOC_MAP_DIFFUSE + 5] = GetShaderLocation(pbr, "texture5");

    locViewPos = GetShaderLocation(pbr, "viewPos");
    locKeyDir = GetShaderLocation(pbr, "keyDir");
    locKeyColor = GetShaderLocation(pbr, "keyColor");
    locAmbient = GetShaderLocation(pbr, "ambientColor");
    locFogColor = GetShaderLocation(pbr, "fogColor");
    locFogDensity = GetShaderLocation(pbr, "fogDensity");
    locLightPos = GetShaderLocation(pbr, "lightPos[0]");
    locLightCol = GetShaderLocation(pbr, "lightCol[0]");
    locLightCount = GetShaderLocation(pbr, "lightCount");
    locFlashIdx = GetShaderLocation(pbr, "flashLightIndex");
    locFlashDir = GetShaderLocation(pbr, "flashDir");
    locConeInner = GetShaderLocation(pbr, "flashConeInner");
    locConeOuter = GetShaderLocation(pbr, "flashConeOuter");
    locFlashIntensity = GetShaderLocation(pbr, "flashIntensity");
    locRough = GetShaderLocation(pbr, "materialRough");
    locMetal = GetShaderLocation(pbr, "materialMetal");
    locEmissiveColor = GetShaderLocation(pbr, "emissiveColor");
    locEmissiveStrength = GetShaderLocation(pbr, "emissiveStrength");
    locUseMaps = GetShaderLocation(pbr, "useMaps");
    locUvScale = GetShaderLocation(pbr, "uvScale");
    locShadowEnabled = GetShaderLocation(pbr, "shadowEnabled");
    locHitFlash = GetShaderLocation(pbr, "hitFlash");
    locUnlit = GetShaderLocation(pbr, "unlit");
    locShadowLightVP = GetShaderLocation(shadow, "lightVP");

    locRainCamPos = GetShaderLocation(rain, "camPos");
    locRainCamRight = GetShaderLocation(rain, "camRight");
    locRainTime = GetShaderLocation(rain, "time");
    locRainAmount = GetShaderLocation(rain, "rainAmount");

    locPostResolution = GetShaderLocation(post, "resolution");
    locPostTime = GetShaderLocation(post, "time");
    locPostExposure = GetShaderLocation(post, "exposure");
    locPostBloom = GetShaderLocation(post, "bloomStrength");
    locPostGrain = GetShaderLocation(post, "grainAmount");
    locPostVignette = GetShaderLocation(post, "vignetteStrength");
    locPostDamage = GetShaderLocation(post, "damageFlash");
    locPostLowHealth = GetShaderLocation(post, "lowHealth");
    locPostFade = GetShaderLocation(post, "fadeToBlack");
    locPostWarm = GetShaderLocation(post, "warmTint");

    auto loadSet = [](const char* folder, const char* stem, Texture2D& diff, Texture2D& nor, Texture2D& rough, Texture2D& ao) {
        auto load = [&](const char* suffix) -> Texture2D {
            const std::string path = std::string("assets/textures/") + folder + "/" + stem + suffix;
            if (!FileExists(path.c_str())) return Texture2D{};
            Texture2D tex = LoadTexture(path.c_str());
            GenTextureMipmaps(&tex);
            SetTextureFilter(tex, TEXTURE_FILTER_TRILINEAR);
            SetTextureWrap(tex, TEXTURE_WRAP_REPEAT);
            return tex;
        };
        diff = load("_diff_1k.jpg");
        nor = load("_nor_gl_1k.jpg");
        rough = load("_rough_1k.jpg");
        ao = load("_ao_1k.jpg");
    };
    loadSet("asphalt_02", "asphalt_02", pavedDiff, pavedNor, pavedRough, pavedAo);
    loadSet("concrete_floor_worn_001", "concrete_floor_worn_001", concreteDiff, concreteNor, concreteRough, concreteAo);
    loadSet("metal_plate", "metal_plate", metalDiff, metalNor, metalRough, metalAo);
    hasTex[1] = pavedDiff.id != 0;
    hasTex[2] = concreteDiff.id != 0;
    hasTex[3] = metalDiff.id != 0;

    // Shadow map target (fixed 1024x1024).
    shadowDepthId = rlLoadTextureDepth(kShadowSize, kShadowSize, false);
    shadowColorId = rlLoadTexture(nullptr, kShadowSize, kShadowSize, RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 1);
    shadowFbo = rlLoadFramebuffer();
    rlFramebufferAttach(shadowFbo, shadowColorId, RL_ATTACHMENT_COLOR_CHANNEL0, RL_ATTACHMENT_TEXTURE2D, 0);
    rlFramebufferAttach(shadowFbo, shadowDepthId, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
    shadowReady = rlFramebufferComplete(shadowFbo);
    shadowDepthTex = Texture2D{};
    shadowDepthTex.id = shadowDepthId;
    shadowDepthTex.width = kShadowSize;
    shadowDepthTex.height = kShadowSize;
    shadowDepthTex.mipmaps = 1;
    shadowDepthTex.format = 0;

    auto makeMat = [&](const Shader& shader, Texture2D diff, Texture2D nor, Texture2D rough, Texture2D ao, bool withShadow) -> Material {
        Material m{};
        m.shader = shader;
        m.maps = static_cast<MaterialMap*>(MemAlloc(sizeof(MaterialMap) * kMaterialMaps));
        std::memset(m.maps, 0, sizeof(MaterialMap) * kMaterialMaps);
        for (int i = 0; i < kMaterialMaps; ++i) {
            m.maps[i].color = WHITE;
            m.maps[i].value = 0.0f;
        }
        if (shader.id == pbr.id) {
            m.maps[0].texture = diff.id != 0 ? diff : white;
            m.maps[2].texture = nor.id != 0 ? nor : white;
            m.maps[3].texture = rough.id != 0 ? rough : white;
            m.maps[4].texture = ao.id != 0 ? ao : white;
            if (withShadow) m.maps[5].texture = shadowDepthTex;
        } else {
            for (int i = 0; i < kMaterialMaps; ++i) m.maps[i].texture.id = 0;
        }
        return m;
    };
    matFlat = makeMat(pbr, Texture2D{}, Texture2D{}, Texture2D{}, Texture2D{}, true);
    matAsphalt = makeMat(pbr, pavedDiff, pavedNor, pavedRough, pavedAo, true);
    matConcrete = makeMat(pbr, concreteDiff, concreteNor, concreteRough, concreteAo, true);
    matMetal = makeMat(pbr, metalDiff, metalNor, metalRough, metalAo, true);
    shadowMat = makeMat(shadow, Texture2D{}, Texture2D{}, Texture2D{}, Texture2D{}, false);
    rainMat = makeMat(rain, Texture2D{}, Texture2D{}, Texture2D{}, Texture2D{}, false);

    // Rain streak mesh: static random volume points; vertex shader wraps them around the camera.
    {
        const int streaks = 850;
        const int vcount = streaks * 4;
        float* verts = static_cast<float*>(MemAlloc(sizeof(float) * vcount * 3));
        float* uvs = static_cast<float*>(MemAlloc(sizeof(float) * vcount * 2));
        unsigned short* idx = static_cast<unsigned short*>(MemAlloc(sizeof(unsigned short) * streaks * 6));
        std::uint32_t state = 0xC0FFEE14u;
        auto rnd = [&state]() {
            state ^= state << 13;
            state ^= state >> 17;
            state ^= state << 5;
            return static_cast<float>(state & 0xFFFFFF) / 16777215.0f;
        };
        const float tc[4][2] = {{0.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f}, {0.0f, 1.0f}};
        for (int i = 0; i < streaks; ++i) {
            const float x = (rnd() * 2.0f - 1.0f) * 17.0f;
            const float y = rnd() * 16.0f;
            const float z = (rnd() * 2.0f - 1.0f) * 17.0f;
            for (int k = 0; k < 4; ++k) {
                const int v = i * 4 + k;
                verts[v * 3 + 0] = x;
                verts[v * 3 + 1] = y;
                verts[v * 3 + 2] = z;
                uvs[v * 2 + 0] = tc[k][0];
                uvs[v * 2 + 1] = tc[k][1];
            }
            unsigned short* q = idx + i * 6;
            const unsigned short base = static_cast<unsigned short>(i * 4);
            q[0] = base;
            q[1] = static_cast<unsigned short>(base + 1);
            q[2] = static_cast<unsigned short>(base + 2);
            q[3] = base;
            q[4] = static_cast<unsigned short>(base + 2);
            q[5] = static_cast<unsigned short>(base + 3);
        }
        rainMesh = Mesh{};
        rainMesh.vertexCount = vcount;
        rainMesh.triangleCount = streaks * 2;
        rainMesh.vertices = verts;
        rainMesh.texcoords = uvs;
        rainMesh.indices = idx;
        UploadMesh(&rainMesh, false);
    }

    ensureSceneTargets(width, height);
    return true;
}

void Renderer::Impl::ensureSceneTargets(int w, int h) {
    if (postReady && sceneW == w && sceneH == h) return;
    destroySceneTargets();
    sceneW = w;
    sceneH = h;
    const int formats[2] = {highQuality ? RL_PIXELFORMAT_UNCOMPRESSED_R16G16B16A16 : RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8,
                            RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    const int attempts = highQuality ? 2 : 1;
    for (int attempt = 0; attempt < attempts; ++attempt) {
        sceneFormat = formats[attempt];
        sceneColorId = rlLoadTexture(nullptr, w, h, sceneFormat, 1);
        if (sceneColorId == 0) continue;
        sceneDepthId = rlLoadTextureDepth(w, h, false);
        sceneFbo = rlLoadFramebuffer();
        rlFramebufferAttach(sceneFbo, sceneColorId, RL_ATTACHMENT_COLOR_CHANNEL0, RL_ATTACHMENT_TEXTURE2D, 0);
        rlFramebufferAttach(sceneFbo, sceneDepthId, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
        if (rlFramebufferComplete(sceneFbo)) {
            postReady = true;
            break;
        }
        if (sceneFbo != 0) rlUnloadFramebuffer(sceneFbo);
        if (sceneDepthId != 0) rlUnloadTexture(sceneDepthId);
        if (sceneColorId != 0) rlUnloadTexture(sceneColorId);
        sceneFbo = sceneColorId = sceneDepthId = 0;
    }
    if (postReady) {
        sceneTex = Texture2D{};
        sceneTex.id = sceneColorId;
        sceneTex.width = w;
        sceneTex.height = h;
        sceneTex.mipmaps = 1;
        sceneTex.format = sceneFormat;
        SetTextureFilter(sceneTex, TEXTURE_FILTER_BILINEAR);
        SetTextureWrap(sceneTex, TEXTURE_WRAP_CLAMP);
    }
}

void Renderer::Impl::shutdown() {
    destroySceneTargets();
    destroyShadowTarget();
    UnloadMesh(cube);
    UnloadMesh(sphere);
    UnloadMesh(cylinder);
    UnloadMesh(plane);
    if (rainMesh.vaoId > 0) UnloadMesh(rainMesh);
    UnloadTexture(white);
    for (Texture2D* t : {&pavedDiff, &pavedNor, &pavedRough, &pavedAo, &concreteDiff, &concreteNor, &concreteRough,
                         &concreteAo, &metalDiff, &metalNor, &metalRough, &metalAo}) {
        if (t->id != 0) UnloadTexture(*t);
    }
    for (Material* m : {&matFlat, &matAsphalt, &matConcrete, &matMetal, &shadowMat, &rainMat}) {
        if (m->maps != nullptr) MemFree(m->maps);
    }
    if (IsShaderValid(pbr)) UnloadShader(pbr);
    if (IsShaderValid(shadow)) UnloadShader(shadow);
    if (IsShaderValid(rain)) UnloadShader(rain);
    if (IsShaderValid(post)) UnloadShader(post);
}

}  // namespace cp14::render

namespace cp14::render {

void Renderer::Impl::drawWorld(const Game& game, const RenderState& rs, bool shadowPass) {
    const world::LevelLayout& level = game.layout();
    auto emit = [&](Mesh mesh, const Matrix& m, const Surface& s) {
        if (shadowPass) {
            drawShadowMesh(mesh, m);
        } else {
            drawMesh(mesh, m, s);
        }
    };

    if (!shadowPass) {
        const float w = level.maxX - level.minX;
        const float d = level.maxZ - level.minZ;
        const Vec3 c{(level.minX + level.maxX) * 0.5f, 0.0f, (level.minZ + level.maxZ) * 0.5f};
        Surface floor = textured(1, WHITE, 1.0f, 0.0f, 15.0f);
        drawMesh(plane, trs(c, {w, 1.0f, d}, 0.0f, 0.0f), floor);
    }

    for (const world::Obstacle& o : level.obstacles) {
        if (o.material == world::MaterialId::Asphalt) continue;
        const Vec3 center{o.center.x, o.height * 0.5f, o.center.z};
        const Vec3 size{o.halfX * 2.0f, o.height, o.halfZ * 2.0f};
        const Matrix m = trs(center, size, 0.0f, 0.0f);
        Surface s = flat(tint(0.5f, 0.5f, 0.5f), 0.9f, 0.0f);
        switch (o.material) {
            case world::MaterialId::Concrete:
            case world::MaterialId::Dock:
            case world::MaterialId::Barrier:
                s = textured(2, tint(0.64f, 0.64f, 0.60f), 1.0f, 0.0f, 1.5f);
                break;
            case world::MaterialId::Office:
                s = textured(2, tint(0.78f, 0.78f, 0.74f), 1.0f, 0.0f, 2.0f);
                break;
            case world::MaterialId::ContainerRed:
                s = textured(3, tint(0.55f, 0.13f, 0.10f), 0.85f, 0.55f, 2.0f);
                break;
            case world::MaterialId::ContainerBlue:
                s = textured(3, tint(0.12f, 0.24f, 0.40f), 0.85f, 0.55f, 2.0f);
                break;
            case world::MaterialId::PumpRed:
                s = flat(tint(0.55f, 0.08f, 0.07f), 0.45f, 0.35f);
                break;
            case world::MaterialId::Crate:
                s = textured(2, tint(0.50f, 0.42f, 0.30f), 0.95f, 0.0f, 1.2f);
                break;
            case world::MaterialId::Fence:
                s = textured(3, tint(0.20f, 0.23f, 0.27f), 0.9f, 0.45f, 3.0f);
                break;
            case world::MaterialId::LightPole:
                s = flat(tint(0.14f, 0.15f, 0.17f), 0.6f, 0.6f);
                break;
            case world::MaterialId::Shutter: {
                if (!o.solid) {
                    if (!shadowPass) {
                        const Vec3 raised{o.center.x, o.height * 0.5f + o.height * 0.55f, o.center.z};
                        drawMesh(cube, trs(raised, size, 0.0f, 0.0f),
                                 textured(3, tint(0.30f, 0.30f, 0.33f), 0.7f, 0.7f, 1.5f));
                        Surface glow = glowing(tint(1.0f, 0.35f, 0.20f), {1.0f, 0.28f, 0.12f},
                                               1.2f + rs.extractionGlow * 2.2f);
                        drawMesh(cube,
                                 trs({o.center.x, 0.12f, o.center.z + o.halfZ + 0.08f},
                                     {o.halfX * 1.9f, 0.24f, 0.12f}, 0.0f, 0.0f),
                                 glow);
                    }
                    continue;
                }
                s = textured(3, tint(0.34f, 0.36f, 0.40f), 0.7f, 0.75f, 1.5f);
                break;
            }
            default:
                break;
        }
        emit(cube, m, s);
    }

    if (!shadowPass) {
        for (const world::LightDef& l : level.lights) {
            drawMesh(cylinder, trs({l.position.x, l.position.y * 0.5f, l.position.z}, {0.16f, l.position.y, 0.16f}, 0.0f, 0.0f),
                     flat(tint(0.12f, 0.13f, 0.15f), 0.6f, 0.6f));
            const bool wide = l.position.z < -19.0f;
            drawMesh(cube, trs({l.position.x, l.position.y + 0.12f, l.position.z}, {wide ? 1.7f : 0.5f, 0.14f, 0.5f}, 0.0f, 0.0f),
                     flat(tint(0.10f, 0.11f, 0.12f), 0.5f, 0.6f));
            drawMesh(sphere, trs({l.position.x, l.position.y, l.position.z - 0.12f}, {0.36f, 0.26f, 0.36f}, 0.0f, 0.0f),
                     glowing(tint(l.color.x, l.color.y, l.color.z), l.color, 3.4f * l.intensity));
        }
    }
}

void Renderer::Impl::drawPickups(const Game& game, const RenderState& rs, bool shadowPass) {
    auto emit = [&](Mesh mesh, const Matrix& m, const Surface& s) {
        if (shadowPass) {
            drawShadowMesh(mesh, m);
        } else {
            drawMesh(mesh, m, s);
        }
    };
    for (const Pickup& p : game.pickups()) {
        if (!p.active) continue;
        const float bob = std::sin(rs.time * 3.0f + p.position.x * 0.7f + p.position.z) * 0.08f;
        const Vec3 pos{p.position.x, 0.55f + bob, p.position.z};
        if (p.kind == PickupKind::Health) {
            Surface s = glowing(tint(1.0f, 0.80f, 0.36f), {1.0f, 0.55f, 0.16f}, 1.8f);
            s.unlit = 1.0f;
            const Matrix root = trs(pos, {0.34f, 0.11f, 0.11f}, rs.time * 1.2f, 0.0f);
            emit(cube, root, s);
            emit(cube, MatrixMultiply(trs({0.0f, 0.0f, 0.0f}, {0.105f, 3.0f, 0.105f}, 0.0f, 0.0f), root), s);
        } else {
            Surface s = glowing(tint(0.95f, 0.70f, 0.35f), {1.0f, 0.50f, 0.12f}, 1.3f);
            s.unlit = 1.0f;
            emit(cube, trs(pos, {0.30f, 0.22f, 0.22f}, rs.time * 1.4f, 0.25f), s);
        }
    }
}

void Renderer::Impl::drawZombies(const Game& game, const RenderState& rs, bool shadowPass) {
    auto emit = [&](Mesh mesh, const Matrix& m, const Surface& s) {
        if (shadowPass) {
            drawShadowMesh(mesh, m);
        } else {
            drawMesh(mesh, m, s);
        }
    };
    for (int i = 0; i < kZombiePoolSize; ++i) {
        const Zombie& z = game.zombies().at(i);
        if (!z.active && !z.dying) continue;
        const bool dying = z.dying;
        const Vec2 p = z.active ? lerp(rs.prevZombiePos[static_cast<std::size_t>(i)], z.position, rs.alpha) : z.position;
        const bool runner = z.kind == ZombieKind::Runner;
        const float flash = clampf(z.hitFlash, 0.0f, 1.0f);

        // Spawn: claw up out of the ground with arms reaching and a slight sway.
        const float spawnProg = dying ? 1.0f : clampf(z.spawnTime / kZombieSpawnTime, 0.0f, 1.0f);
        const float emerge = 1.0f - spawnProg;
        const float spawnEase = 1.0f - emerge * emerge;
        // Death: fall backwards (forwards on every fourth kill) and settle on the ground.
        const float deathProg = dying ? clampf(z.deathTime / kZombieDeathTime, 0.0f, 1.0f) : 0.0f;
        const float fallEase = deathProg < 0.82f ? (deathProg / 0.82f) * (deathProg / 0.82f)
                                                : 1.0f - 0.06f * std::sin((deathProg - 0.82f) / 0.18f * kPi);
        const float fallPitch = dying ? fallEase * 1.46f * z.deathDir : 0.0f;
        const float yOff = dying ? 0.12f * fallEase : -2.05f * (1.0f - spawnEase);
        const float sway = (!dying && emerge > 0.001f && !rs.reducedMotion)
                               ? std::sin(rs.time * 20.0f + static_cast<float>(i)) * 0.06f * emerge
                               : 0.0f;
        const Matrix root = trs({p.x, yOff, p.z}, {1.0f, 1.0f, 1.0f}, z.yaw + sway, fallPitch);

        const float lean = (runner ? 0.32f : 0.12f) + 0.42f * emerge;
        const float ph = z.animPhase;
        const float moveAmt = (dying || spawnProg < 1.0f) ? 0.0f : clampf(length(z.velocity) / 1.2f, 0.15f, 1.0f);

        Surface torso = flat(runner ? tint(0.45f, 0.26f, 0.23f) : tint(0.36f, 0.42f, 0.33f), 0.9f, 0.0f);
        Surface pants = flat(tint(0.17f, 0.18f, 0.21f), 0.92f, 0.0f);
        Surface skin = flat(runner ? tint(0.62f, 0.48f, 0.44f) : tint(0.60f, 0.58f, 0.48f), 0.85f, 0.0f);
        torso.hitFlash = flash;
        pants.hitFlash = flash;
        skin.hitFlash = flash;

        const float swingL = std::sin(ph) * 0.55f * moveAmt;
        const float swingR = -swingL;
        emit(cylinder, MatrixMultiply(trs({-0.15f, 0.42f, std::sin(swingL) * 0.13f}, {0.19f, 0.84f, 0.19f}, 0.0f, swingL), root), pants);
        emit(cylinder, MatrixMultiply(trs({0.15f, 0.42f, std::sin(swingR) * 0.13f}, {0.19f, 0.84f, 0.19f}, 0.0f, swingR), root), pants);

        emit(cylinder, MatrixMultiply(trs({0.0f, 1.14f - lean * 0.12f, -lean * 0.12f}, {0.62f, 0.78f, 0.44f}, 0.0f, lean), root), torso);

        const float armSwing = std::sin(ph * 0.5f) * 0.22f * moveAmt;
        float armPitch = runner ? (-0.85f + armSwing) : (-1.18f + armSwing);
        float armPitchR = runner ? (-0.95f - armSwing) : (-1.05f - armSwing);
        // Clawing up out of the ground: arms reach higher; dying: arms drop limp.
        armPitch -= 0.6f * emerge;
        armPitchR -= 0.6f * emerge;
        armPitch += 0.85f * fallEase;
        armPitchR += 0.85f * fallEase;
        emit(cylinder, MatrixMultiply(trs({-0.33f, 1.16f, -0.22f}, {0.15f, 0.64f, 0.15f}, 0.0f, armPitch), root), torso);
        emit(cylinder, MatrixMultiply(trs({0.33f, 1.16f, -0.22f}, {0.15f, 0.64f, 0.15f}, 0.0f, armPitchR), root), torso);

        const float headDrop = 1.62f - lean * 0.32f;
        emit(sphere, MatrixMultiply(trs({0.0f, headDrop, -0.06f - lean * 0.30f}, {0.40f, 0.44f, 0.40f}, 0.0f, 0.0f), root), skin);

        if (!shadowPass && (!dying || fallEase < 0.6f)) {
            const float eyeGlow = 2.6f * (1.0f - fallEase);
            Surface eyes = glowing(runner ? tint(1.0f, 0.2f, 0.15f) : tint(1.0f, 0.6f, 0.25f),
                                   runner ? Vec3{1.0f, 0.12f, 0.06f} : Vec3{1.0f, 0.5f, 0.12f}, eyeGlow);
            eyes.unlit = 1.0f;
            const float eyeY = headDrop + 0.04f;
            const float eyeZ = -0.26f - lean * 0.30f;
            emit(sphere, MatrixMultiply(trs({-0.085f, eyeY, eyeZ}, {0.07f, 0.055f, 0.05f}, 0.0f, 0.0f), root), eyes);
            emit(sphere, MatrixMultiply(trs({0.085f, eyeY, eyeZ}, {0.07f, 0.055f, 0.05f}, 0.0f, 0.0f), root), eyes);
        }
    }
}

void Renderer::Impl::drawDecals(const Vfx& vfx) {
    for (const Decal& d : vfx.decals) {
        if (!d.active) continue;
        const float fade = clampf(d.life / 0.8f, 0.0f, 1.0f);
        Surface s = d.kind == 0 ? flat(tint(0.035f, 0.035f, 0.035f), 1.0f, 0.0f)
                                : flat(tint(0.22f, 0.02f, 0.02f), 1.0f, 0.0f);
        s.unlit = 1.0f;
        s.color.a = static_cast<unsigned char>(fade * 255.0f);
        drawMesh(cube, basisUp(d.position, d.normal, {d.size, 0.018f, d.size}), s);
    }
}

void Renderer::Impl::drawTracers(const Vfx& vfx) {
    for (const Tracer& t : vfx.tracers) {
        if (!t.active) continue;
        const Vec3 delta = t.to - t.from;
        const float len = length(delta);
        if (len < 0.05f) continue;
        const Vec3 dirv = delta / len;
        const Vec3 mid = (t.from + t.to) * 0.5f;
        const float fade = clampf(t.life / t.maxLife, 0.0f, 1.0f);
        Surface s = glowing(Color{t.r, t.g, t.b, 255}, {1.0f, 0.62f, 0.25f}, 3.0f * fade);
        s.unlit = 1.0f;
        drawMesh(cube, basisUp(mid, dirv, {t.width, len, t.width}), s);
    }
}

void Renderer::Impl::drawParticles(const Vfx& vfx) {
    for (const Particle& p : vfx.particles) {
        if (!p.active) continue;
        const float f = clampf(p.life / p.maxLife, 0.0f, 1.0f);
        const Color c{p.r, p.g, p.b, static_cast<unsigned char>(clampf(f * 1.6f, 0.0f, 1.0f) * 255.0f)};
        if (p.kind == 3) {
            Surface s = flat(tint(0.84f, 0.66f, 0.32f), 0.35f, 0.9f);
            drawMesh(cube, trs(p.position, {0.018f, 0.008f, 0.042f}, p.angle, p.angle * 0.6f), s);
            continue;
        }
        Surface s;
        if (p.kind == 1) {
            s = flat(tint(0.34f, 0.025f, 0.02f), 0.45f, 0.0f);
        } else {
            s = glowing(c, {p.r / 255.0f, p.g / 255.0f, p.b / 255.0f}, 2.2f * f + 0.3f);
            s.unlit = 1.0f;
        }
        const float sizeMul = p.kind == 4 ? (0.55f + 0.75f * f) : (0.35f + 0.65f * f);
        const float sz = p.size * sizeMul;
        if (p.kind == 2) {
            drawMesh(cube, trs(p.position, {sz, sz, sz}, p.angle, 0.0f), s);
        } else {
            drawMesh(sphere, trs(p.position, {sz * 2.0f, sz * 2.0f, sz * 2.0f}, 0.0f, 0.0f), s);
        }
    }
}

}  // namespace cp14::render

namespace cp14::render {

void Renderer::Impl::drawViewModel(const Game& game, const RenderState& rs, Vec3 eye, float yaw, float pitch, Vec3 fwd,
                                   Vec3 right) {
    (void)fwd;
    (void)right;
    const Player& player = game.player();
    const bool shotgun = game.loadout().activeId() == WeaponId::Shotgun;
    const float recoil = clampf(rs.fireKick, 0.0f, 1.0f);
    const float motion = rs.reducedMotion ? 0.45f : 1.0f;
    const float shotKick = recoil * motion;
    const float reloadP = rs.reloading ? clampf(rs.reloadProgress, 0.0f, 1.0f) : 0.0f;
    const float reloadDip = rs.reloading ? std::sin(reloadP * kPi) * motion : 0.0f;

    rlDisableDepthTest();

    const float bobScale = clampf(player.speed / 4.5f, 0.0f, 1.0f) * (1.0f - aimBlend * 0.8f);
    const float bobX = std::sin(player.stepTime * 2.0f) * 0.010f * bobScale;
    const float bobY = -std::fabs(std::cos(player.stepTime * 2.0f)) * 0.012f * bobScale + 0.004f;
    // Pistol aiming is a scope view: the HUD draws the scope lens and the 3D pistol lowers out of the frame.
    const float aimX = shotgun ? 0.085f : 0.17f;
    const float aimY = shotgun ? -0.095f : -0.34f;
    const float aimZ = shotgun ? -0.03f : 0.0f;
    if (!shotgun && aimBlend > 0.45f) return;
    Vec3 base;
    base.x = (shotgun ? 0.19f : 0.16f) * (1.0f - aimBlend) + aimX * aimBlend + bobX + reloadDip * (shotgun ? -0.06f : -0.055f);
    base.y = (shotgun ? -0.20f : -0.17f) * (1.0f - aimBlend) + aimY * aimBlend + bobY - rs.swapAnim * 0.28f -
             reloadDip * 0.17f - reloadDip * reloadDip * 0.04f + shotKick * 0.012f;
    base.z = (shotgun ? -0.36f : -0.34f) * (1.0f - aimBlend) + aimZ * aimBlend + shotKick * (shotgun ? 0.085f : 0.05f) +
             reloadDip * 0.03f;

    const Matrix parent = MatrixMultiply(basisPitch(yaw, pitch), translateMat(eye));
    // Muzzle kick pitches the gun up on every shot; reloading rolls it inward and tips the barrel down.
    const float gunPitch = shotKick * (shotgun ? 0.17f : 0.12f) - reloadDip * 0.32f;
    const float gunYaw = reloadDip * (shotgun ? -0.18f : 0.22f);
    const Matrix gunRoot = MatrixMultiply(parent, MatrixMultiply(translateMat(base), basisPitch(gunYaw, gunPitch)));
    auto part = [&](Mesh mesh, Vec3 local, Vec3 scale, float pitchRot, const Surface& s) {
        drawMesh(mesh, MatrixMultiply(trs(local, scale, 0.0f, pitchRot), gunRoot), s);
    };

    Surface steel = flat(tint(0.20f, 0.22f, 0.25f), 0.35f, 0.85f);
    Surface dark = flat(tint(0.11f, 0.115f, 0.125f), 0.6f, 0.5f);
    Surface wood = flat(tint(0.30f, 0.19f, 0.11f), 0.7f, 0.05f);
    Surface glove = flat(tint(0.14f, 0.16f, 0.13f), 0.9f, 0.0f);

    if (!shotgun) {
        // Slide blowback on fire; magazine drops out and is seated again during a reload.
        const float slide = shotKick * 0.055f;
        float magDrop = 0.0f;
        if (rs.reloading) {
            if (reloadP < 0.25f) magDrop = reloadP / 0.25f;
            else if (reloadP < 0.62f) magDrop = 1.0f;
            else if (reloadP < 0.85f) magDrop = 1.0f - (reloadP - 0.62f) / 0.23f;
        }
        magDrop *= motion;
        part(cube, {0.0f, 0.015f, -0.26f + slide}, {0.052f, 0.075f, 0.24f}, 0.0f, steel);
        part(cube, {0.0f, 0.03f, -0.40f + slide}, {0.032f, 0.03f, 0.07f}, 0.0f, dark);
        if (magDrop < 0.96f) {
            part(cube, {0.0f, -0.075f - magDrop * 0.26f, -0.175f + magDrop * 0.05f}, {0.05f, 0.125f, 0.07f}, 0.25f, dark);
        }
        part(cube, {0.0f, -0.035f, -0.27f}, {0.028f, 0.012f, 0.085f}, 0.0f, dark);
        part(cube, {0.0f, 0.058f, -0.37f + slide}, {0.012f, 0.016f, 0.03f}, 0.0f, steel);
        part(cube, {0.005f, -0.07f, -0.16f}, {0.08f, 0.095f, 0.11f}, 0.0f, glove);
    } else {
        // Pump handle rides the recoil back on each shot and cycles with every shell loaded.
        const float pump = shotKick * 0.085f + (rs.reloading ? std::sin(reloadP * kPi) * 0.07f * motion : 0.0f);
        part(cube, {0.0f, 0.02f, -0.28f}, {0.068f, 0.092f, 0.32f}, 0.0f, steel);
        part(cylinder, {0.0f, 0.055f, -0.62f}, {0.055f, 0.60f, 0.055f}, -kPi * 0.5f, dark);
        part(cylinder, {0.0f, 0.005f, -0.58f}, {0.045f, 0.50f, 0.045f}, -kPi * 0.5f, dark);
        part(cube, {0.0f, 0.0f, -0.47f + pump}, {0.078f, 0.074f, 0.19f}, 0.0f, wood);
        part(cube, {0.0f, -0.035f, -0.04f}, {0.062f, 0.105f, 0.26f}, 0.0f, wood);
        part(cube, {0.0f, 0.09f, -0.90f}, {0.012f, 0.02f, 0.02f}, 0.0f, steel);
        part(cube, {-0.005f, -0.05f, -0.47f + pump}, {0.095f, 0.075f, 0.11f}, 0.0f, glove);
    }

    // Muzzle flash: a brief hot burst at the barrel tip on each shot.
    if (shotKick > 0.55f) {
        const float f = (shotKick - 0.55f) / 0.45f;
        Surface flash = glowing(tint(1.0f, 0.76f, 0.40f), Vec3{1.0f, 0.55f, 0.2f}, 2.4f * f + 1.0f);
        flash.unlit = 1.0f;
        const Vec3 muzzle = shotgun ? Vec3{0.0f, 0.055f, -0.98f} : Vec3{0.0f, 0.03f, -0.50f};
        const float size = (shotgun ? 0.028f : 0.02f) + 0.022f * f;
        drawMesh(sphere, MatrixMultiply(trs(muzzle, {size, size, size * 1.8f}, 0.0f, 0.0f), gunRoot), flash);
    }

    rlEnableDepthTest();
}

void Renderer::Impl::drawRain(const RenderState& rs, Vec3 eye, Vec3 right, float time) {
    if (rainMesh.vaoId == 0) return;
    rlEnableShader(rain.id);
    const float cp[3] = {eye.x, eye.y, eye.z};
    const float cr[3] = {right.x, 0.0f, right.z};
    rlSetUniform(locRainCamPos, cp, SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(locRainCamRight, cr, SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(locRainTime, &time, SHADER_UNIFORM_FLOAT, 1);
    rlSetUniform(locRainAmount, &rs.rainAmount, SHADER_UNIFORM_FLOAT, 1);
    rlDisableDepthMask();
    rlSetBlendMode(RL_BLEND_ALPHA);
    DrawMesh(rainMesh, rainMat, translateMat({0.0f, 0.0f, 0.0f}));
    rlEnableDepthMask();
    rlEnableShader(rlGetShaderIdDefault());
}

void Renderer::Impl::drawPost(const RenderState& rs, float healthFraction) {
    if (!postReady) return;
    ClearBackground(BLACK);
    BeginShaderMode(post);
    // raylib 6 BeginShaderMode only selects the program for the next batch flush; rlSetUniform needs it bound.
    rlEnableShader(post.id);
    const float resolution[2] = {static_cast<float>(sceneW), static_cast<float>(sceneH)};
    rlSetUniform(locPostResolution, resolution, SHADER_UNIFORM_VEC2, 1);
    rlSetUniform(locPostTime, &rs.time, SHADER_UNIFORM_FLOAT, 1);
    const float exposure = 1.15f;
    rlSetUniform(locPostExposure, &exposure, SHADER_UNIFORM_FLOAT, 1);
    const float bloom = (rs.highQuality && !rs.reducedMotion) ? 0.55f : 0.0f;
    rlSetUniform(locPostBloom, &bloom, SHADER_UNIFORM_FLOAT, 1);
    const float grain = rs.reducedMotion ? 0.0f : 0.035f;
    rlSetUniform(locPostGrain, &grain, SHADER_UNIFORM_FLOAT, 1);
    const float vignette = 1.0f;
    rlSetUniform(locPostVignette, &vignette, SHADER_UNIFORM_FLOAT, 1);
    const float damage = clampf(rs.damageFlash, 0.0f, 1.0f);
    rlSetUniform(locPostDamage, &damage, SHADER_UNIFORM_FLOAT, 1);
    const float lowHealth = clampf((0.45f - healthFraction) / 0.45f, 0.0f, 1.0f);
    rlSetUniform(locPostLowHealth, &lowHealth, SHADER_UNIFORM_FLOAT, 1);
    const float fade = clampf(rs.fadeToBlack, 0.0f, 1.0f);
    rlSetUniform(locPostFade, &fade, SHADER_UNIFORM_FLOAT, 1);
    rlSetUniform(locPostWarm, &rs.rainAmount, SHADER_UNIFORM_FLOAT, 1);
    const Rectangle src{0.0f, 0.0f, static_cast<float>(sceneW), static_cast<float>(sceneH)};
    const Rectangle dst{0.0f, 0.0f, static_cast<float>(GetScreenWidth()), static_cast<float>(GetScreenHeight())};
    DrawTexturePro(sceneTex, src, dst, Vector2{0.0f, 0.0f}, 0.0f, WHITE);
    EndShaderMode();
}

void Renderer::Impl::render(const Game& game, const RenderState& rs, const Vfx& vfx) {
    const int sw = GetScreenWidth();
    const int sh = GetScreenHeight();
    if (sw <= 0 || sh <= 0) return;
    ensureSceneTargets(sw, sh);

    const Player& player = game.player();
    const Vec2 ppos = lerp(rs.prevPlayerPos, player.position, rs.alpha);
    const float yaw = rs.prevYaw + (player.yaw - rs.prevYaw) * rs.alpha;
    const float pitch = clampf(rs.prevPitch + (player.pitch - rs.prevPitch) * rs.alpha, -1.45f, 1.45f);
    const float jumpY = rs.prevJump + (player.jumpHeight - rs.prevJump) * rs.alpha;
    const Vec3 eyeBase{ppos.x, player.groundY + jumpY + player.eyeHeight, ppos.z};

    const float dt = clampf(GetFrameTime(), 0.0f, 0.1f);
    const bool pistolActive = game.loadout().activeId() == WeaponId::Pistol;
    const bool aimAllowed = player.aiming && !game.loadout().current().reloading && !game.loadout().swapping() &&
                            !(pistolActive && player.crouching);
    aimBlend += ((aimAllowed ? 1.0f : 0.0f) - aimBlend) * clampf(dt * 16.0f, 0.0f, 1.0f);

    const Vec3 fwd{std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)};
    const Vec3 right{std::cos(yaw), 0.0f, std::sin(yaw)};

    Vec3 eye = eyeBase;
    if (!rs.reducedMotion && vfx.shake > 0.001f) {
        const float amp = vfx.shake * 0.03f;
        eye.x += std::sin(rs.time * 61.0f) * amp;
        eye.y += std::sin(rs.time * 53.0f + 1.3f) * amp;
        eye.z += std::cos(rs.time * 47.0f) * amp;
    }

    float fov = 72.0f + (player.sprinting ? 3.5f : 0.0f);
    const float aimFov = pistolActive ? 42.0f : 56.0f;
    fov = fov + (aimFov - fov) * aimBlend;

    cam.position = Vector3{eye.x, eye.y, eye.z};
    cam.target = Vector3{eye.x + fwd.x * 10.0f, eye.y + fwd.y * 10.0f, eye.z + fwd.z * 10.0f};
    cam.up = Vector3{0.0f, 1.0f, 0.0f};
    cam.fovy = fov;
    cam.projection = CAMERA_PERSPECTIVE;

    flickerTime += dt;
    float flicker = 0.92f + 0.08f * std::sin(flickerTime * 37.0f) * std::sin(flickerTime * 11.3f);
    if (player.health < 30.0f) flicker *= (std::sin(flickerTime * 23.0f) > -0.35f) ? 1.0f : 0.35f;

    if (shadowReady) {
        const Matrix lightView = MatrixLookAt(Vector3{eye.x, eye.y, eye.z},
                                              Vector3{eye.x + fwd.x * 10.0f, eye.y + fwd.y * 10.0f, eye.z + fwd.z * 10.0f},
                                              Vector3{0.0f, 1.0f, 0.0f});
        const Matrix lightProj = MatrixPerspective(80.0f * DEG2RAD, 1.0f, 0.12f, 36.0f);
        const Matrix lightVP = MatrixMultiply(lightView, lightProj);
        rlDrawRenderBatchActive();
        rlEnableFramebuffer(shadowFbo);
        rlViewport(0, 0, kShadowSize, kShadowSize);
        rlClearColor(255, 255, 255, 255);
        rlClearScreenBuffers();
        rlEnableDepthTest();
        rlEnableShader(shadow.id);
        rlSetUniformMatrix(locShadowLightVP, lightVP);
        drawWorld(game, rs, true);
        drawZombies(game, rs, true);
        drawPickups(game, rs, true);
        rlEnableFramebuffer(0);
        rlEnableShader(rlGetShaderIdDefault());
    }

    if (postReady) {
        rlDrawRenderBatchActive();
        rlEnableFramebuffer(sceneFbo);
        rlViewport(0, 0, sw, sh);
        rlClearColor(6, 9, 13, 255);
        rlClearScreenBuffers();
        rlEnableDepthTest();
    } else {
        ClearBackground(Color{6, 9, 13, 255});
    }

    BeginMode3D(cam);
    rlViewport(0, 0, sw, sh);

    rlEnableShader(pbr.id);
    auto u3 = [](int loc, float x, float y, float z) {
        const float v[3] = {x, y, z};
        rlSetUniform(loc, v, SHADER_UNIFORM_VEC3, 1);
    };
    u3(locViewPos, eye.x, eye.y, eye.z);
    u3(locKeyDir, 0.257f, 0.874f, 0.411f);
    u3(locKeyColor, 0.075f, 0.10f, 0.145f);
    u3(locAmbient, 0.055f, 0.068f, 0.092f);
    u3(locFogColor, 0.016f, 0.024f, 0.036f);
    float fogDensity = (rs.reducedMotion ? 0.018f : 0.026f) + rs.rainAmount * 0.008f;
    rlSetUniform(locFogDensity, &fogDensity, SHADER_UNIFORM_FLOAT, 1);

    Vector4 lp[8]{};
    Vector4 lc[8]{};
    int lightCount = 0;
    for (const world::LightDef& l : game.layout().lights) {
        if (lightCount >= 5) break;
        lp[lightCount] = Vector4{l.position.x, l.position.y, l.position.z, l.range};
        lc[lightCount] = Vector4{l.color.x * l.intensity, l.color.y * l.intensity, l.color.z * l.intensity, 1.0f};
        ++lightCount;
    }
    const int flashIndex = lightCount;
    lp[lightCount] = Vector4{eye.x + fwd.x * 0.2f + right.x * 0.14f, eye.y + fwd.y * 0.2f - 0.14f,
                             eye.z + fwd.z * 0.2f + right.z * 0.14f, 32.0f};
    lc[lightCount] = Vector4{2.3f * flicker, 0.94f * 2.3f * flicker, 0.82f * 2.3f * flicker, 1.0f};
    ++lightCount;
    if (vfx.muzzleFlash > 0.02f && lightCount < 8) {
        lp[lightCount] = Vector4{vfx.muzzlePos.x, vfx.muzzlePos.y, vfx.muzzlePos.z, 12.0f};
        lc[lightCount] = Vector4{7.0f * vfx.muzzleFlash, 0.62f * 7.0f * vfx.muzzleFlash,
                                 0.28f * 7.0f * vfx.muzzleFlash, 1.0f};
        ++lightCount;
    }
    rlSetUniform(locLightPos, lp, SHADER_UNIFORM_VEC4, 8);
    rlSetUniform(locLightCol, lc, SHADER_UNIFORM_VEC4, 8);
    rlSetUniform(locLightCount, &lightCount, SHADER_UNIFORM_INT, 1);
    rlSetUniform(locFlashIdx, &flashIndex, SHADER_UNIFORM_INT, 1);
    u3(locFlashDir, fwd.x, fwd.y, fwd.z);
    float coneInner = 0.9511f;
    float coneOuter = 0.8660f;
    rlSetUniform(locConeInner, &coneInner, SHADER_UNIFORM_FLOAT, 1);
    rlSetUniform(locConeOuter, &coneOuter, SHADER_UNIFORM_FLOAT, 1);
    rlSetUniform(locFlashIntensity, &flicker, SHADER_UNIFORM_FLOAT, 1);
    float shadowOn = shadowReady ? 1.0f : 0.0f;
    rlSetUniform(locShadowEnabled, &shadowOn, SHADER_UNIFORM_FLOAT, 1);

    drawWorld(game, rs, false);
    drawPickups(game, rs, false);
    drawZombies(game, rs, false);
    drawDecals(vfx);
    drawTracers(vfx);
    drawParticles(vfx);
    if (rs.showViewmodel) drawViewModel(game, rs, eye, yaw, pitch, fwd, right);

    if (vfx.muzzleFlash > 0.02f) {
        rlDisableDepthTest();
        Surface glow = glowing(tint(1.0f, 0.72f, 0.36f), {1.0f, 0.60f, 0.22f}, 2.4f * vfx.muzzleFlash);
        glow.unlit = 1.0f;
        const float fsz = 0.035f + 0.065f * vfx.muzzleFlash;
        drawMesh(sphere, trs(vfx.muzzlePos, {fsz, fsz * 0.8f, fsz}, 0.0f, 0.0f), glow);
        rlEnableDepthTest();
    }

    drawRain(rs, eye, right, rs.time);
    EndMode3D();
    rlEnableShader(rlGetShaderIdDefault());

    if (postReady) {
        rlDrawRenderBatchActive();
        rlEnableFramebuffer(0);
        rlViewport(0, 0, sw, sh);
        drawPost(rs, player.maxHealth > 0.0f ? player.health / player.maxHealth : 0.0f);
    }
}

}  // namespace cp14::render

namespace cp14::render {

Renderer::Renderer() = default;
Renderer::~Renderer() { shutdown(); }

bool Renderer::init(int width, int height, bool highQuality) {
    impl_ = new Impl();
    if (!impl_->init(width, height, highQuality)) {
        error_ = "Shader or graphics resource initialisation failed";
        delete impl_;
        impl_ = nullptr;
        ready_ = false;
        return false;
    }
    ready_ = true;
    return true;
}

void Renderer::shutdown() {
    if (impl_ != nullptr) {
        impl_->shutdown();
        delete impl_;
        impl_ = nullptr;
    }
    ready_ = false;
}

void Renderer::resize(int width, int height) {
    if (impl_ != nullptr && width > 0 && height > 0) impl_->ensureSceneTargets(width, height);
}

void Renderer::setQuality(bool high) {
    if (impl_ == nullptr || impl_->highQuality == high) return;
    impl_->highQuality = high;
    impl_->destroySceneTargets();
}

void Renderer::render(const Game& game, const RenderState& rs, const Vfx& vfx) {
    if (impl_ == nullptr) return;
    impl_->render(game, rs, vfx);
    cam_ = impl_->cam;
}

bool Renderer::projectToScreen(Vec3 world, Vector2& out) const {
    if (!ready_) return false;
    const Vec3 toWorld{world.x - cam_.position.x, world.y - cam_.position.y, world.z - cam_.position.z};
    const Vec3 fwd{cam_.target.x - cam_.position.x, cam_.target.y - cam_.position.y, cam_.target.z - cam_.position.z};
    if (dot(toWorld, fwd) <= 0.05f) return false;
    out = GetWorldToScreen(Vector3{world.x, world.y, world.z}, cam_);
    return true;
}

}  // namespace cp14::render
