#pragma once
#include "Config.hpp"

namespace fl {

inline void normalize(FluidiumConfig& c) {
  c.version = FluidiumConfig{}.version;
  c.lod.levelCount = std::clamp(c.lod.levelCount, 1, 4);
  c.lod.vramPoolMB = std::clamp(c.lod.vramPoolMB, 64, 2048);
  c.lod.cacheMemoryMB = std::clamp(c.lod.cacheMemoryMB, 4, 1024);
  c.lod.distanceChunks = std::clamp(c.lod.distanceChunks, 8, 256);
  c.lod.vanillaDistanceChunks = std::clamp(c.lod.vanillaDistanceChunks, 2, 96);
  c.distantGeneration.maxMultiplier = std::clamp(c.distantGeneration.maxMultiplier, 1.f, 2.f);   // hard cap: 2x vanilla
  c.culling.hzbIntervalFrames = std::clamp(c.culling.hzbIntervalFrames, 1, 8);
  c.culling.queryLatencyFrames = std::clamp(c.culling.queryLatencyFrames, 2, 3);
  c.entities.meshletTriangles = std::clamp(c.entities.meshletTriangles, 64, 128);
  c.entities.skipEntitiesInLod = true;                                                          // spec: no entities in LOD chunks
}

}  // namespace fl
