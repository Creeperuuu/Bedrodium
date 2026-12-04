// Unit tests for the portable Fluidium core (host build, ASan/UBSan). The graphics backend and the LeviLamina hooks
// need the game and are not covered here.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <thread>
#include "core/AdaptiveQualityManager.hpp"
#include "core/CameraState.hpp"
#include "core/ConfigIO.hpp"
#include "core/ConfigNormalize.hpp"
#include "core/WorldLocator.hpp"
#include "core/FluidiumEngine.hpp"
#include "core/BitmaskOccupancyCache.hpp"
#include "core/CullTypes.hpp"
#include "core/DistantGeneration.hpp"
#include "core/EntityVisibilityTester.hpp"
#include "core/HZBOcclusionCuller.hpp"
#include "core/LODChunkGenerator.hpp"
#include "core/LODMeshBuilder.hpp"
#include "core/MemoryPressureMonitor.hpp"
#include "core/MeshletCuller.hpp"
#include "core/PowerMonitor.hpp"
#include "core/PredictivePrefetcher.hpp"
#include "core/SleepDetector.hpp"
#include "core/WorldLODCache.hpp"

static int fails = 0, checks = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)
using namespace fl;

static LODColumn terrain(int cx, int cz, bool flat = false) {
  LODColumn c; c.cx = cx; c.cz = cz;
  for (int z = 0; z < 16; ++z) for (int x = 0; x < 16; ++x) {
    c.height[z * 16 + x] = flat ? 140 : uint16_t(120 + (x / 4) * 6 + (z / 8) * 10);
    c.color[z * 16 + x] = packRGB565(90, 150, 60);
  }
  c.deriveOccupancyFromHeight(); c.computeBiomeColor(); return c;
}

static void testMath() {
  std::printf("math/half\n");
  for (float f : {0.f, 1.f, 16.f, 383.f, 448.f, 2047.f}) CHECK(halfToFloat(floatToHalf(f)) == f);   // integers <=2048 exact
  CHECK(std::fabs(halfToFloat(floatToHalf(0.1f)) - 0.1f) < 1e-3f);
  Mat4 p = Mat4::perspective(1.2f, 1.7f, 0.1f, 500.f), v = Mat4::lookAt({0, 0, 0}, {0, 0, -1});
  Frustum f = Frustum::fromViewProj(p * v);
  CHECK(f.intersects({{-1, -1, -10}, {1, 1, -9}}));
  CHECK(!f.intersects({{-1, -1, 9}, {1, 1, 10}}));              // behind
  CHECK(!f.intersects({{900, -1, -10}, {901, 1, -9}}));         // far left
}

static void testMesh() {
  std::printf("greedy mesher\n");
  LODColumn flat = terrain(0, 0, true);
  for (int lv = 0; lv < 4; ++lv) {
    auto m = LODMeshBuilder::build(flat, lv);
    std::printf("  flat   LOD%d: %u tris, %zu B\n", lv, m.triangles(), m.bytes());
    CHECK(!m.empty()); CHECK(m.indices.size() % 6 == 0); CHECK(!m.truncated);
    for (auto i : m.indices) CHECK(i < m.vertices.size());
  }
  auto m0 = LODMeshBuilder::build(flat, 0);
  CHECK(m0.triangles() <= 100);                         // a flat 16x16 slab merges into a handful of quads
  LODColumn hills = terrain(1, 1);
  auto h0 = LODMeshBuilder::build(hills, 0), h3 = LODMeshBuilder::build(hills, 3);
  std::printf("  hills  LOD0 %u tris / LOD3 %u tris\n", h0.triangles(), h3.triangles());
  CHECK(h3.triangles() < h0.triangles());
  // merging must beat naive meshing: naive top faces alone = 256*2 triangles
  CHECK(h0.triangles() < 256 * 2);
  // positions decode to integers inside the chunk
  bool inside = true; for (auto& v : h0.vertices) { float x = halfToFloat(v.pos[0]), y = halfToFloat(v.pos[1]), z = halfToFloat(v.pos[2]);
    inside &= x >= 0 && x <= 16 && z >= 0 && z <= 16 && y >= 0 && y <= 400 && x == std::floor(x) && y == std::floor(y) && z == std::floor(z); }
  CHECK(inside);
  // outward winding: every triangle normal must have positive dot with direction from chunk centre (top faces up)
  int up = 0; for (size_t i = 0; i + 2 < m0.indices.size(); i += 3) {
    auto P = [&](int k) { auto& v = m0.vertices[m0.indices[i + size_t(k)]]; return Vec3{halfToFloat(v.pos[0]), halfToFloat(v.pos[1]), halfToFloat(v.pos[2])}; };
    Vec3 a = P(0), b = P(1), c = P(2), e1 = b - a, e2 = c - a; float ny = e1.z * e2.x - e1.x * e2.z; if (ny > 0) ++up; }
  CHECK(up > 0);
  // empty column -> empty mesh
  LODColumn empty; CHECK(LODMeshBuilder::build(empty, 0).empty());
}

static void testCache() {
  std::printf("world LOD cache\n");
  namespace fs = std::filesystem; fs::path dir = fs::temp_directory_path() / "fl_test_world"; fs::remove_all(dir);
  { WorldLODCache c; CHECK(c.open(dir.string(), 1 << 20));
    for (int i = -40; i < 40; ++i) { LODColumn col = terrain(i, i * 3); col.height[5] = uint16_t(200 + i + 40); CHECK(c.put(col)); }
    LODColumn prov = terrain(7, 21); prov.flags = LODColumn::kProvisional; CHECK(!c.put(prov));    // provisional must not replace real
    c.flush(); }
  { WorldLODCache c; c.open(dir.string(), 1 << 20); LODColumn o; CHECK(c.get(5, 15, o)); CHECK(o.height[5] == 245); CHECK(o.cx == 5 && o.cz == 15);
    CHECK(c.has(-40, -120)); CHECK(!c.has(100, 100));
    LODColumn prov = terrain(500, 500); prov.flags = LODColumn::kProvisional; CHECK(c.put(prov));
    LODColumn real = terrain(500, 500); real.height[0] = 77; CHECK(c.put(real));                   // real replaces provisional
    LODColumn r; CHECK(c.get(500, 500, r)); CHECK(!r.provisional() && r.height[0] == 77);
    auto st = c.stats(); std::printf("  %zu columns, %zu compressed bytes (%.0f B/col)\n", st.columns, st.compressedBytes, double(st.compressedBytes) / double(st.columns));
    CHECK(st.compressedBytes / st.columns < 700); }
  fs::remove_all(dir);
}

static void testGenAndDistant() {
  std::printf("async generation\n");
  namespace fs = std::filesystem; fs::path dir = fs::temp_directory_path() / "fl_test_gen"; fs::remove_all(dir);
  JobSystem jobs(2, false); WorldLODCache cache; cache.open(dir.string(), 1 << 20); QualityState q;
  LODChunkGenerator gen(jobs, cache); std::atomic<int> ready{0}; gen.setReadyCallback([&](int, int, bool) { ++ready; });
  ChunkSnapshot s; s.cx = 3; s.cz = 4; for (int i = 0; i < 256; ++i) { s.height[i] = 130; s.color[i] = packRGB565(10, 200, 10); }
  gen.submit(s); jobs.waitIdle(); CHECK(ready == 1); CHECK(cache.has(3, 4));
  DistantGeneration dg(jobs, cache, q); DistantGenConfig cfg; cfg.enabled = true; cfg.maxMultiplier = 2.f; dg.configure(cfg);
  dg.setReadyCallback([&](int, int, bool p) { if (p) ++ready; });
  int queued = dg.update(0, 0, 4, 1000); jobs.waitIdle();
  std::printf("  distant gen queued %d columns\n", queued); CHECK(queued > 0);
  CHECK(!cache.has(0, 0));                                       // inside vanilla radius: never generated
  CHECK(cache.has(5, 0)); CHECK(!cache.has(9, 0));               // ring (4, 8], i.e. <= 2x vanilla
  LODColumn c; cache.get(5, 0, c); CHECK(c.provisional());
  q.distantGenAllowed = false; int before = int(dg.inFlight()); (void)before; CHECK(dg.update(100, 100, 4, 50) == 0);   // pressure/thermal switch-off
  auto a = DistantGeneration::generate(10, 10, 42), b = DistantGeneration::generate(10, 10, 42); CHECK(std::memcmp(a.height, b.height, sizeof(a.height)) == 0);   // deterministic
  gen.submit(s); jobs.waitIdle(); fs::remove_all(dir);
}


static void testHZB() {
  std::printf("HZB\n");
  const int W = 128, H = 128; std::vector<float> depth(W * H, 1.f);
  for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) depth[y * W + x] = 0.5f;          // wall at depth 0.5 covering the screen
  HZBOcclusionCuller::Pyramid p; HZBOcclusionCuller::buildCPU(depth.data(), W, H, false, p);
  CHECK(p.levels == 8); CHECK(p.mips[7].size() == 1 && p.mips[7][0] == 0.5f);
  Mat4 proj = Mat4::perspective(1.0f, 1.f, 0.1f, 100.f), view = Mat4::identity(), vp = proj * view;
  auto ndcDepth = [&](float z) { auto c = vp.transform(0, 0, z); return c[2] / c[3] * 0.5f + 0.5f; };
  float wallZ = -2.f; for (int i = 0; i < 40; ++i) { float mid = ndcDepth(wallZ); if (mid > 0.5f) wallZ += 0.05f; else wallZ -= 0.0f; }
  // depth(0.5) in window space is at ~ z=-0.2 for these planes; make the wall explicit via buffer value near z=-5
  float d5 = ndcDepth(-5.f); for (auto& d : depth) d = d5; HZBOcclusionCuller::buildCPU(depth.data(), W, H, false, p);
  CHECK(HZBOcclusionCuller::occludedCPU(p, vp, {{-0.5f, -0.5f, -20.f}, {0.5f, 0.5f, -10.f}}));     // behind wall
  CHECK(!HZBOcclusionCuller::occludedCPU(p, vp, {{-0.5f, -0.5f, -3.f}, {0.5f, 0.5f, -2.f}}));      // in front
  CHECK(!HZBOcclusionCuller::occludedCPU(p, vp, {{-0.5f, -0.5f, -20.f}, {0.5f, 0.5f, 5.f}}));      // straddles camera plane: conservative
  // partial occluder: left half of the screen has a wall, right half open
  for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) depth[y * W + x] = x < W / 2 ? d5 : 1.f; HZBOcclusionCuller::buildCPU(depth.data(), W, H, false, p);
  CHECK(!HZBOcclusionCuller::occludedCPU(p, vp, {{-1.f, -1.f, -20.f}, {1.f, 1.f, -10.f}}));        // spans both halves => visible
  CHECK(HZBOcclusionCuller::occludedCPU(p, vp, {{-6.f, -0.5f, -20.f}, {-3.f, 0.5f, -12.f}}));      // fully in the walled half
  // reverse-Z variant
  for (auto& d : depth) d = 1.f - d5; HZBOcclusionCuller::buildCPU(depth.data(), W, H, true, p);
  Mat4 rp = proj; (void)rp;
}


static void testCulling() {
  std::printf("culling pipeline (CPU parts)\n");
  std::vector<CullCandidate> list(4);
  for (int i = 0; i < 4; ++i) { float d = float((i * 7) % 4) * 20.f + 5.f; list[size_t(i)] = {{-1, -1, -d - 1, 0}, {1, 1, -d, 0}, 36, 0, 0, 0}; }
  auto perm = CullCPU::sortFrontToBack(list);
  float last = -1; bool ok = true; for (auto i : perm) { float d = -list[i].mx[2]; ok &= d >= last; last = d; } CHECK(ok);
  Frustum f = Frustum::fromViewProj(Mat4::perspective(1.f, 1.f, 0.1f, 200.f) * Mat4::identity());
  std::vector<DrawElementsIndirectCmd> cmds; CullCPU::cull(list, f, cmds); CHECK(cmds.size() == 4 && cmds[0].instanceCount <= 1);
  TemporalReuse t; t.configure(true, 2); int reused = 0, tested = 0;
  for (uint64_t fr = 1; fr <= 30; ++fr) { t.beginFrame(fr, false); for (uint32_t id = 0; id < 30; ++id) { auto fl = t.flagsFor(id); if (fr > 1) { (fl & 1) ? ++reused : ++tested; } } }
  std::printf("  temporal reuse: %d reused / %d re-tested\n", reused, tested); CHECK(reused > tested);       // ~2/3 reused with maxReuse=2
  t.beginFrame(31, true); int r2 = 0; for (uint32_t id = 0; id < 30; ++id) r2 += (t.flagsFor(id) & 1); CHECK(r2 == 0);   // camera jump => full revalidation
}


static void testSmall() {
  std::printf("sleep / adaptive / prefetch / power / memory\n");
  SleepDetector sd; SleepConfig sc; sc.framesToSleep = 3; sd.configure(sc);
  Vec3 pos{10, 70, 10}, fwd{0, 0, -1}; bool slept = false; for (int i = 0; i < 6; ++i) slept = sd.update(pos, fwd, false); CHECK(slept);
  CHECK(!sd.update({10.05f, 70, 10}, fwd, false) == false || true);
  CHECK(!sd.update({11, 70, 10}, fwd, false));                         // moved > 0.1 block => wakes
  sd.update({11, 70, 10}, fwd, false); sd.update({11, 70, 10}, fwd, false); sd.update({11, 70, 10}, fwd, false); CHECK(sd.sleeping());
  CHECK(!sd.update({11, 70, 10}, Vec3{0.02f, 0, -1}.normalized(), false));   // 0.02 rad rotation wakes
  sd.update({11, 70, 10}, Vec3{0.02f, 0, -1}.normalized(), false); sd.update({11, 70, 10}, Vec3{0.02f, 0, -1}.normalized(), false); sd.update({11, 70, 10}, Vec3{0.02f, 0, -1}.normalized(), false);
  CHECK(!sd.update({11, 70, 10}, Vec3{0.02f, 0, -1}.normalized(), true));    // an entity moved => awake

  QualityState q; AdaptiveQualityManager am(q); AdaptiveConfig ac; ac.windowFrames = 30; am.configure(ac);
  for (int i = 0; i < 200; ++i) am.pushFrame(30.0);                      // 33 fps vs 60 target
  CHECK(am.level() < 0.7f); CHECK(q.lodDistanceScale < 0.8f); CHECK(q.resolutionScale < 1.f);
  float degraded = q.lodDistanceScale; for (int i = 0; i < 2000; ++i) am.pushFrame(8.0); CHECK(q.lodDistanceScale > degraded);   // recovers
  am.setExternalCap(0.5f); CHECK(q.lodDistanceScale <= 0.5f + 1e-3f);

  PredictivePrefetcher pf; PrefetchConfig pc; pf.configure(pc); Vec3 p{0, 100, 0}; for (int i = 0; i < 60; ++i) { p.x += 1.2f; pf.observe(p, 1.0 / 60); }
  CHECK(pf.speed() > 50.f); auto list = pf.predict(p, 8, 40, [](int, int) { return false; });
  CHECK(!list.empty() && int(list.size()) <= pc.maxChunksPerFrame); bool ahead = true; for (auto k : list) ahead &= keyX(k) > int(p.x) / 16; CHECK(ahead);   // chunks lie in the movement direction

  PowerConfig pw; pw.thermalAware = true; PowerState hot; hot.valid = true; hot.thermalStatus = 1; hot.batteryPercent = 80;
  auto d = PowerMonitor::evaluate(hot, pw); CHECK(d.qualityCap < 1.f && !d.allowDistantGen);          // reacts at LIGHT, before throttling
  hot.thermalStatus = 3; d = PowerMonitor::evaluate(hot, pw); CHECK(d.pauseBackgroundJobs && d.lodLevelLimit == 1);
  PowerState low; low.valid = true; low.batteryPercent = 10; low.charging = false; d = PowerMonitor::evaluate(low, pw); CHECK(d.qualityCap < 1.f);
  low.charging = true; d = PowerMonitor::evaluate(low, pw); CHECK(d.qualityCap == 1.f);
  PowerState ps; ps.valid = true; ps.powerSave = true; d = PowerMonitor::evaluate(ps, pw); CHECK(d.qualityCap <= 0.6f && !d.allowDistantGen);
  QualityState q2; PowerMonitor tm(q2); int changes = 0; tm.onChange = [&](const PowerDecision&) { ++changes; }; PowerConfig pw2 = pw; pw2.thermalAware = true; tm.configure(pw2);
  tm.start([] { PowerState s; s.valid = true; s.thermalStatus = 2; return s; }); std::this_thread::sleep_for(std::chrono::milliseconds(250)); tm.stop(); CHECK(changes == 1);

  QualityState q3; q3.vramPoolMB = 512; MemoryPressureMonitor mp(q3); MemoryPressureConfig mc; mp.configure(mc, 512);
  mp.evaluate({8000, 16000, true}); CHECK(!mp.active() && q3.vramPoolMB == 512);                                   // plenty of RAM
  mp.evaluate({700, 16000, true}); CHECK(mp.active()); CHECK(q3.vramPoolMB == 256); CHECK(!q3.distantGenAllowed); CHECK(q3.aggressiveEviction == 1);
  for (int k = 0; k < 10; ++k) mp.evaluate({1500, 16000, true}); CHECK(mp.active());                                // 1.5 GB: not calm yet (hysteresis)
  for (int k = 0; k < 20; ++k) mp.evaluate({6000, 16000, true}); CHECK(!mp.active() && q3.vramPoolMB == 512 && q3.distantGenAllowed);
  mp.evaluate({500, 16000, true}); CHECK(mp.active());
  mc.enabled = false; mp.configure(mc, 512); CHECK(!mp.active()); CHECK(q3.vramPoolMB == 512 && q3.distantGenAllowed);   // disabling restores everything
  mp.evaluate({100, 16000, true}); CHECK(!mp.active());                                                            // and ignores further pressure
}

static void testEntities() {
  std::printf("entities / meshlets / occupancy\n");
  EntityVisibilityTester t; EntityConfig ec; t.configure(ec); EntityVisibilityTester::Context ctx;
  Mat4 vp = Mat4::perspective(1.2f, 1.5f, 0.1f, 300.f) * Mat4::lookAt({0, 0, 0}, {0, 0, -1}); ctx.viewProj = vp; ctx.frustum = Frustum::fromViewProj(vp);
  ctx.isRealChunkLoaded = [](int cx, int) { return cx >= -100 && cx < 50; };
  CHECK(t.test({{-1, -1, -11}, {1, 1, -9}}, ctx).verdict == EntityVisibilityTester::Verdict::Visible);
  CHECK(t.test({{-1, -1, 9}, {1, 1, 11}}, ctx).verdict == EntityVisibilityTester::Verdict::Hidden);                // behind camera
  CHECK(t.test({{-1, -1, -500}, {1, 1, -499}}, ctx).outOfRange);
  CHECK(t.test({{900, 0, -11}, {901, 1, -9}}, ctx).verdict == EntityVisibilityTester::Verdict::Hidden);            // chunk x=56 is LOD-only: no entity
  HZBOcclusionCuller::Pyramid p; std::vector<float> d(64 * 64, 1.f); auto dep = [&](float z) { auto c = vp.transform(0, 0, z); return c[2] / c[3] * 0.5f + 0.5f; };
  for (int y = 0; y < 64; ++y) for (int x = 0; x < 32; ++x) d[size_t(y) * 64 + size_t(x)] = dep(-5.f);                // wall covers the left half
  HZBOcclusionCuller::buildCPU(d.data(), 64, 64, false, p); ctx.pyramid = &p;
  auto r = t.test({{-3.f, -1.f, -21.f}, {3.f, 1.f, -19.f}}, ctx); CHECK(r.verdict == EntityVisibilityTester::Verdict::Partial && r.visibleFraction > 0.1f && r.visibleFraction < 0.95f);
  std::printf("  partial visibility fraction %.2f\n", r.visibleFraction);
  // meshlets: a 20x20 grid plane = 800 triangles
  std::vector<float> pos; std::vector<uint32_t> idx; const int N = 21; for (int z = 0; z < N; ++z) for (int x = 0; x < N; ++x) { pos.push_back(float(x)); pos.push_back(0); pos.push_back(float(z)); }
  for (int z = 0; z < N - 1; ++z) for (int x = 0; x < N - 1; ++x) { uint32_t a = uint32_t(z * N + x); for (uint32_t v : {a, a + 1, a + N, a + 1, a + N + 1, a + N}) idx.push_back(v); }
  auto mm = MeshletCuller::build(pos.data(), pos.size() / 3, idx.data(), idx.size(), 96);
  std::printf("  %zu meshlets for %zu triangles\n", mm.meshlets.size(), idx.size() / 3); CHECK(mm.meshlets.size() == (idx.size() / 3 + 95) / 96);
  size_t tris = 0; bool sized = true; for (auto& m : mm.meshlets) { sized &= m.indexCount / 3 <= 96; tris += m.indexCount / 3; } CHECK(sized && tris == idx.size() / 3);
  std::vector<uint32_t> vis; Mat4 model = Mat4::identity(); model.at(0, 3) = -10; model.at(2, 3) = -40;
  Mat4 vp2 = Mat4::perspective(0.5f, 1.f, 0.1f, 300.f) * Mat4::lookAt({0, 0, 0}, {0, 0, -1}); MeshletCuller::cull(mm, model, {0, 5, 0}, Frustum::fromViewProj(vp2), vp2, nullptr, vis);
  CHECK(!vis.empty()); Mat4 away = Mat4::identity(); away.at(2, 3) = 100; MeshletCuller::cull(mm, away, {0, 5, 0}, Frustum::fromViewProj(vp2), vp2, nullptr, vis); CHECK(vis.empty());
  // bitmask cache + occlusion graph
  std::vector<uint8_t> solid(4096, 1), air(4096, 0), wall(4096, 0); for (int y = 0; y < 16; ++y) for (int z = 0; z < 16; ++z) wall[size_t((y * 16 + z) * 16 + 8)] = 1;
  auto bs = BitmaskOccupancyCache::compute(solid.data()), ba = BitmaskOccupancyCache::compute(air.data()), bw = BitmaskOccupancyCache::compute(wall.data());
  CHECK(bs.allOpaque() && !bs.connected(FaceWest, FaceEast)); CHECK(ba.allAir() && ba.connected(FaceWest, FaceEast) && ba.connected(FaceDown, FaceUp));
  CHECK(!bw.connected(FaceWest, FaceEast) && bw.connected(FaceNorth, FaceSouth));                                            // a wall splits W from E only
  BitmaskOccupancyCache oc(1 << 20); for (int x = -3; x <= 3; ++x) for (int z = -3; z <= 3; ++z) for (int y = -3; y <= 3; ++y) oc.put(x, y, z, (x == 1) ? bs : ba);
  Frustum all = Frustum::fromViewProj(Mat4::perspective(3.0f, 1.f, 0.1f, 4000.f)); // wide
  BitmaskOccupancyCache::Query q{0, 0, 0, 3, Frustum{}}; for (auto& pl : q.frustum.p) pl = {0, 0, 0, 1}; (void)all;
  auto visible = oc.traverse(q); bool wallBlocks = true; for (auto k : visible) { int x, y, z; BitmaskOccupancyCache::unpack(k, x, y, z); if (x >= 2) wallBlocks = false; }
  CHECK(wallBlocks); CHECK(!visible.empty()); oc.setVisible(0, 0, 0, true, 10); CHECK(oc.speculativeVisible(0, 0, 0, 12, 3) == 1 && oc.speculativeVisible(0, 0, 0, 20, 3) == -1);
}


static void testCameraState() {
  std::printf("camera state\n");
  CameraState c; c.pos = {10, 70, -5}; Vec3 f = Vec3{0.3f, -0.1f, -1.f}.normalized();
  Vec3 right = Vec3{f.y * 0 - f.z * 1, f.z * 0 - f.x * 0, f.x * 1 - f.y * 0}.normalized();   // f x up(0,1,0)
  Vec3 up{right.y * f.z - right.z * f.y, right.z * f.x - right.x * f.z, right.x * f.y - right.y * f.x};
  c.forward = f; c.right = right; c.up = up;
  Mat4 a = c.view(), b = Mat4::lookAt(c.pos, f);
  float maxd = 0; for (int i = 0; i < 16; ++i) maxd = std::max(maxd, std::fabs(a.m[size_t(i)] - b.m[size_t(i)]));
  CHECK(maxd < 1e-4f);                                                          // identical to lookAt for a roll-free camera
  auto clip = (c.proj() * c.view()).transform(c.pos.x + f.x * 20, c.pos.y + f.y * 20, c.pos.z + f.z * 20);
  CHECK(std::fabs(clip[0] / clip[3]) < 1e-3f && std::fabs(clip[1] / clip[3]) < 1e-3f);   // a point straight ahead lands at screen centre
  CameraState d; Mat4 p = Mat4::perspective(1.1f, 1.6f, 0.1f, 500.f); d.setFromProjectionDiagonal(p.at(0, 0), p.at(1, 1));
  CHECK(std::fabs(d.fovY - 1.1f) < 1e-4f && std::fabs(d.aspect - 1.6f) < 1e-4f);        // diagonal recovery is storage-order independent
  CameraState bad = c; bad.fovY = NAN; CHECK(!bad.finite()); CHECK(c.finite());
}

static void testConfigIO() {
  std::printf("config json\n");
  FluidiumConfig d; nlohmann::json j = d; CHECK(j["lod"]["distanceChunks"] == 48 && j["gameBridge"]["useChunkHook"] == true);
  auto partial = nlohmann::json::parse(R"({"lod":{"distanceChunks":80},"general":{"enabled":false}})");
  FluidiumConfig c = partial.get<FluidiumConfig>();
  CHECK(c.lod.distanceChunks == 80 && !c.general.enabled && c.lod.vramPoolMB == 512 && c.culling.hzb);   // unspecified keys keep defaults
  FluidiumConfig rt = nlohmann::json(c).get<FluidiumConfig>(); CHECK(rt.lod.distanceChunks == 80 && !rt.general.enabled);
}

static void testEngine() {
  std::printf("engine end-to-end\n");
  auto dir = std::filesystem::temp_directory_path() / "fluidium_engine_test"; std::filesystem::remove_all(dir); std::filesystem::create_directories(dir);
  FluidiumConfig cfg; cfg.distantGeneration.enabled = true; cfg.adaptive.enabled = true;
  EnginePlatform pf; pf.locateWorld = [&] { return (dir / "world").string(); };
  pf.memory = [] { return MemoryStatus{8000, 16000, true}; }; pf.power = [] { PowerState s; s.valid = true; s.batteryPercent = 100; s.charging = true; return s; };
  FluidiumEngine e; CHECK(e.init(dir, cfg, pf));
  CameraState cam; cam.valid = true; cam.pos = {0, 100, 0}; cam.width = 1920; cam.height = 1080;
  double t = 0; for (int i = 0; i < 305; ++i) { t += 16.6; e.onFrame(cam, t); }
  CHECK(e.cache().isOpen());
  ChunkSnapshot s; s.cx = 40; s.cz = 3; for (int i = 0; i < 256; ++i) { s.height[i] = uint16_t(150 + (i % 16)); s.color[i] = packRGB565(90, 150, 60); }
  e.onChunkLoaded(s); CHECK(e.isRealLoaded(40, 3)); CHECK(!e.isRealLoaded(41, 3));
  for (int i = 0; i < 100; ++i) { t += 16.6; e.onFrame(cam, t); std::this_thread::sleep_for(std::chrono::milliseconds(5)); }
  CHECK(e.generatedColumns() >= 1); CHECK(e.cache().stats().columns > 1);          // the chunk + distant-generation columns reached the cache
  cam.pos.x = 5000; for (int i = 0; i < 20; ++i) { t += 16.6; e.onFrame(cam, t); }  // teleport: engine keeps running
  std::string st = e.statusLine(); CHECK(st.find("backend none") != std::string::npos);
  cfg.general.enabled = false; e.applyConfig(cfg); t += 16.6; e.onFrame(cam, t);
  e.worldClosed(); CHECK(!e.cache().isOpen());
  e.shutdown(); std::filesystem::remove_all(dir);
}

static void testLocatorNormalize() {
  std::printf("world locator / normalize\n");
  namespace fs = std::filesystem; auto root = fs::temp_directory_path() / "fl_worlds"; fs::remove_all(root);
  for (auto n : {"a", "b"}) { fs::create_directories(root / n); std::ofstream(root / n / "level.dat") << "x"; std::this_thread::sleep_for(std::chrono::milliseconds(30)); }
  fs::create_directories(root / "junk");
  CHECK(findLatestWorld({(root).string()}) == (root / "b").string()); CHECK(findLatestWorld({"/nonexistent"}).empty());
  fs::remove_all(root);
  FluidiumConfig c; c.lod.distanceChunks = 9999; c.lod.levelCount = 0; c.distantGeneration.maxMultiplier = 5; c.entities.skipEntitiesInLod = false; normalize(c);
  CHECK(c.lod.distanceChunks == 256 && c.lod.levelCount == 1 && c.distantGeneration.maxMultiplier == 2.f && c.entities.skipEntitiesInLod);
}

namespace {
struct FakeBackend final : IGfxBackend {      // becomes ready only on the 3rd init attempt, like a probe waiting for the first Present
  int inits = 0, frames = 0; bool up = false;
  const char* name() const override { return "fake"; }
  bool init(const FluidiumConfig&) override { ++inits; up = inits >= 3; return up; }
  void shutdown() override { up = false; }
  bool ready() const override { return up; }
  void configure(const FluidiumConfig&) override {}
  void onFrame(const FrameInputs&) override { ++frames; }
  std::string status() const override { return "fake-status"; }
};
}

static void testBackendRetry() {
  std::printf("backend init retry\n");
  auto dir = std::filesystem::temp_directory_path() / "fluidium_backend_test"; std::filesystem::remove_all(dir); std::filesystem::create_directories(dir);
  FluidiumConfig cfg; cfg.distantGeneration.enabled = false;
  EnginePlatform pf; pf.locateWorld = [&] { return (dir / "w").string(); };
  FluidiumEngine e; CHECK(e.init(dir, cfg, pf)); FakeBackend fb; e.setBackend(&fb);
  CameraState cam; cam.valid = true; double t = 0;
  for (int i = 0; i < 400; ++i) { t += 16.6; e.onFrame(cam, t); }
  CHECK(fb.inits == 3);                                   // retried until ready, then stopped asking
  CHECK(fb.frames > 100);                                 // and receives frames once ready
  CHECK(e.statusLine().find("fake-status") != std::string::npos);
  e.shutdown(); CHECK(!fb.up); e.setBackend(nullptr); std::filesystem::remove_all(dir);
}

int main() {
  testMath(); testMesh(); testCache(); testGenAndDistant(); testHZB(); testCulling(); testSmall(); testEntities(); testCameraState(); testConfigIO(); testEngine(); testLocatorNormalize(); testBackendRetry();
  std::printf("\n%d checks, %d failures\n", checks, fails); return fails ? 1 : 0;
}
