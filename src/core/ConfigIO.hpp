#pragma once
// GENERATED from Config.hpp by tools/gen_config_io.py - do not edit by hand.
// JSON (de)serialisation of FluidiumConfig. Missing keys fall back to the defaults in Config.hpp.
#include <nlohmann/json.hpp>
#include "Config.hpp"

namespace fl {
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(GeneralConfig, enabled, debugOverlay, verboseLog)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(LodConfig, enabled, distanceChunks, vanillaDistanceChunks, levelCount, lod1Chunks, lod2Chunks, lod3Chunks, fadeWidth, dynamicDepthBias, vramPoolMB, cacheMemoryMB, persistToDisk)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(DistantGenConfig, enabled, maxMultiplier, tintProvisional, worldSeed)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(CullingConfig, frustum, hzb, hzbIntervalFrames, gpuDriven, temporalReuse, temporalMaxReuseFrames, occlusionQueries, queryLatencyFrames, frontToBackSort, reverseZ)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(PrepassConfig, depthPrepass)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(EntityConfig, visibilityTester, instancing, meshletCulling, meshletTriangles, distanceBlocks, skipEntitiesInLod)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(SpeculativeConfig, bitmaskCache, distanceChunks, cacheMemoryMB)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(AdaptiveConfig, enabled, targetFrameMs, windowFrames, dynamicResolution, minResolutionScale, minLodScale, minEntityScale)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(PowerConfig, thermalAware, batteryAware, lowBatteryPercent, respectPowerSave)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(SleepConfig, enabled, rotationThresholdRad, translationThresholdBlocks, framesToSleep)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(PrefetchConfig, enabled, lookAheadSeconds, maxChunksPerFrame)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(MemoryPressureConfig, enabled)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(GfxConfig, hookDxgi, probeLogEveryPresents)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(GameBridgeConfig, useCameraHook, useChunkHook, useRenderHeightmap, heightmapXMajor, logFirstChunks, worldDirectory)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(FluidiumConfig, version, general, lod, distantGeneration, culling, prepass, entities, speculative, adaptive, power, sleep, prefetch, memoryPressure, gfx, gameBridge)
}  // namespace fl
