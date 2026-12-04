#pragma once
// Fluidium configuration. One struct per optimisation family so the Mod Menu and the launcher's
// config UI (generated from the JSON schema) expose them as separate, independent groups.
#include <string>
#include <vector>

namespace fl {

struct GeneralConfig {
  bool enabled = true;
  bool debugOverlay = false;
  bool verboseLog = false;
};
struct LodConfig {
  bool enabled = true;
  int distanceChunks = 48;          // outer LOD radius, in chunks
  int vanillaDistanceChunks = 12;   // game render distance in chunks (inner LOD radius)
  int levelCount = 4;               // LOD0..LOD3
  float lod1Chunks = 4.f;           // distances (chunks beyond vanilla radius) where level changes
  float lod2Chunks = 12.f;
  float lod3Chunks = 24.f;
  float fadeWidth = 0.15f;          // fraction of the band used for dithered cross-fade
  bool dynamicDepthBias = true;
  int vramPoolMB = 512;
  int cacheMemoryMB = 64;           // in-RAM LOD cache (independent of the speculative bitmask cache)
  bool persistToDisk = true;
};
struct DistantGenConfig {
  bool enabled = false;
  float maxMultiplier = 2.0f;       // <= 2x vanilla distance
  bool tintProvisional = true;
  int worldSeed = 0;
};
struct CullingConfig {
  bool frustum = true;
  bool hzb = true;
  int hzbIntervalFrames = 2;
  bool gpuDriven = true;
  bool temporalReuse = true;
  int temporalMaxReuseFrames = 2;
  bool occlusionQueries = true;
  int queryLatencyFrames = 3;
  bool frontToBackSort = true;
  bool reverseZ = false;
};
struct PrepassConfig {
  bool depthPrepass = true;
};
struct EntityConfig {
  bool visibilityTester = true;     // partial-visibility test
  bool instancing = true;
  bool meshletCulling = true;
  int meshletTriangles = 96;        // 64..128
  float distanceBlocks = 96.f;
  bool skipEntitiesInLod = true;    // always true by spec; exposed for debugging
};
struct SpeculativeConfig {
  bool bitmaskCache = true;
  int distanceChunks = 12;
  int cacheMemoryMB = 32;
};
struct AdaptiveConfig {
  bool enabled = true;
  float targetFrameMs = 16.6f;
  int windowFrames = 90;
  bool dynamicResolution = true;
  float minResolutionScale = 0.6f;
  float minLodScale = 0.4f;
  float minEntityScale = 0.5f;
};
struct PowerConfig {
  bool thermalAware = false;        // Windows exposes no thermal status; kept for providers that supply one
  bool batteryAware = true;
  int lowBatteryPercent = 20;
  bool respectPowerSave = true;     // Windows Battery Saver
};
struct SleepConfig {
  bool enabled = true;
  float rotationThresholdRad = 0.01f;
  float translationThresholdBlocks = 0.1f;
  int framesToSleep = 6;
};
struct PrefetchConfig {
  bool enabled = true;
  float lookAheadSeconds = 2.5f;
  int maxChunksPerFrame = 8;
};
struct MemoryPressureConfig {
  bool enabled = true;              // user can disable completely
};
struct GfxConfig {
  bool hookDxgi = true;             // read-only D3D12/DXGI probe: logs which API the game uses, backbuffer and depth targets; draws nothing
  int  probeLogEveryPresents = 600; // probe summary cadence (frames)
};

struct GameBridgeConfig {
  bool useCameraHook = true;        // read view/projection from the game's mce::Camera each frame
  bool useChunkHook = true;         // feed LevelChunk::changeState(..., Loaded) into the LOD generator
  bool useRenderHeightmap = false;  // read LevelChunk::mRenderHeightmap instead of mHeightmap (client-side chunks may fill one or the other)
  bool heightmapXMajor = false;     // heightmap index = x*16+z instead of z*16+x (flip if LOD terrain looks transposed inside a chunk)
  bool logFirstChunks = true;       // log min/max of both heightmaps for the first chunks, to verify the two settings above
  std::string worldDirectory;       // empty = auto-detect the most recently played world
};

struct FluidiumConfig {
  int version = 1;
  GeneralConfig general;
  LodConfig lod;
  DistantGenConfig distantGeneration;
  CullingConfig culling;
  PrepassConfig prepass;
  EntityConfig entities;
  SpeculativeConfig speculative;
  AdaptiveConfig adaptive;
  PowerConfig power;
  SleepConfig sleep;
  PrefetchConfig prefetch;
  MemoryPressureConfig memoryPressure;
  GfxConfig gfx;
  GameBridgeConfig gameBridge;
};

}  // namespace fl
