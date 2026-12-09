/* SPDX-FileCopyrightText: 2026 Blender Authors
 *
 * SPDX-License-Identifier: Apache-2.0 */

#define __KERNEL_CPU__
#define __DEEP_BOUNDED_POLICY__ 3

#include <cmath>
#include <gtest/gtest.h>
#include <memory>

#include "kernel/device/cpu/compat.h"
#include "kernel/device/cpu/globals.h"
#include "kernel/integrator/state.h"

namespace {
using std::isfinite;
#define __device__
#define __forceinline__ ccl_always_inline
#define __noinline__ ccl_never_inline
inline uint32_t atomicOr(uint32_t *p, const uint32_t v)
{
  const uint32_t before = *p;
  *p |= v;
  return before;
}
inline void atomicAdd(float *p, const float v)
{
  *p += v;
}
#include "kernel/integrator/deep_bounded_records.h"
}  // namespace

#include "kernel/integrator/atmosphere_volume_field.h"
#include "kernel/integrator/deep_bounded_capture.h"

/* Do not interpose a test translation unit's policy body on the renderer's
 * separately compiled CPU policy/ISA variants. Dependencies retain their types. */
#pragma push_macro("CCL_NAMESPACE_BEGIN")
#pragma push_macro("CCL_NAMESPACE_END")
#undef CCL_NAMESPACE_BEGIN
#undef CCL_NAMESPACE_END
#define CCL_NAMESPACE_BEGIN \
  namespace ccl { \
  namespace atmosphere_sun_deep_test {
#define CCL_NAMESPACE_END \
  } \
  }
#include "kernel/integrator/atmosphere_volume_deep.h"
#pragma pop_macro("CCL_NAMESPACE_END")
#pragma pop_macro("CCL_NAMESPACE_BEGIN")

CCL_NAMESPACE_BEGIN
using namespace atmosphere_sun_deep_test;
namespace {
struct AtmosphereDeepFixture {
  float z[DEEP_BOUNDED_K] = {}, back[DEEP_BOUNDED_K] = {};
  DeepBoundedRGBA rgba[DEEP_BOUNDED_K] = {};
  uint32_t object[DEEP_BOUNDED_K] = {}, shader[DEEP_BOUNDED_K] = {};
  uint32_t normal[DEEP_BOUNDED_K] = {};
  uint32_t header = DEEP_BOUNDED_VALID, status = 0;
  float pending[3] = {};
  DeepBoundedBinding binding = {};
  KernelGlobalsCPU base;
  Profiler profiler;
  std::unique_ptr<ThreadKernelGlobalsCPU> kg;
  IntegratorStateCPU state = {};

  AtmosphereDeepFixture()
  {
    binding.packet.root_capacity = 1;
    binding.packet.status_ptr = reinterpret_cast<uint64_t>(&status);
    binding.packet_device = 1;
    binding.headers = reinterpret_cast<uint64_t>(&header);
    binding.no_anchor = reinterpret_cast<uint64_t>(pending);
    binding.raw = {reinterpret_cast<uint64_t>(z),
                   reinterpret_cast<uint64_t>(back),
                   reinterpret_cast<uint64_t>(rgba),
                   reinterpret_cast<uint64_t>(object),
                   reinterpret_cast<uint64_t>(shader),
                   reinterpret_cast<uint64_t>(normal)};
    base.data.cam.type = CAMERA_PERSPECTIVE;
    base.data.cam.worldtocamera = transform_identity();
    kg = std::make_unique<ThreadKernelGlobalsCPU>(base, nullptr, profiler, 0);
    kg->deep_bounded = &binding;
    state.path.visibility = PATH_RAY_VISIBILITY_CAMERA;
    state.path.throughput = one_spectrum();
    Ray ray = {};
    ray.P = make_float3(0, 0, 1);
    ray.D = make_float3(0, 0, 1);
    ray.tmax = 8.0f;
    integrator_state_write_ray(&state, &ray);
  }
};
}  // namespace

TEST(AtmosphereSunDeep, endpoints_and_interior_keep_exactly_one_rgb_anchor)
{
  for (float distance : {0.0f, 4.0f, 8.0f}) {
    AtmosphereDeepFixture f;
    const float anchor = atmosphere_deep_capture_segment(
        f.kg.get(), &f.state, 8.0f, make_float3(.1f), one_float3(), nullptr, distance);
    ASSERT_FLOAT_EQ(anchor, 1.0f + distance);
    deep_bounded_write_atmosphere_rgb(
        f.kg.get(), 0, anchor, rgb_to_spectrum(make_float3(2, 3, 4)));
    ASSERT_EQ(f.status, 0u);
    int points = 0;
    float3 rgb = zero_float3();
    float transmittance = 1;
    for (uint32_t i = 0; i < (f.header & DEEP_BOUNDED_COUNT_MASK); ++i) {
      if (f.shader[i] == DEEP_BOUNDED_ATMOSPHERE_SHADER) {
        ++points;
        EXPECT_FLOAT_EQ(f.z[i], anchor);
        EXPECT_FLOAT_EQ(f.back[i], anchor);
      }
      rgb += make_float3(f.rgba[i].r, f.rgba[i].g, f.rgba[i].b);
      transmittance *= 1.0f - f.rgba[i].a;
    }
    EXPECT_EQ(points, 1);
    EXPECT_EQ(rgb, make_float3(2, 3, 4));
    EXPECT_NEAR(transmittance, std::exp(-.8f), 1e-6f);
  }
}

TEST(AtmosphereSunDeep, mixed_native_intervals_keep_medium_identity_and_rgb_source)
{
  AtmosphereDeepFixture f;
  f.kg->data.kernel_features |= KERNEL_FEATURE_VOLUME;
  DeepCaptureRecord native = {};
  native.z = 1;
  native.z_back = 9;
  native.alpha = -expm1f(-.05f * 8);
  native.object = DEEP_BOUNDED_NONSURFACE | DEEP_BOUNDED_ELIGIBLE;
  native.rgb[0] = .2f;
  ASSERT_TRUE(deep_bounded_append(
      f.kg.get(), &f.state, DeepBoundedSourceKind::VOLUME, native, native.z_back, false));
  ASSERT_GT(atmosphere_deep_capture_segment(
                f.kg.get(), &f.state, 8, make_float3(.1f), one_float3(), nullptr, 3),
            0.0f);
  const uint32_t count = f.header & DEEP_BOUNDED_COUNT_MASK;
  uint32_t intervals = 0;
  float transmission = 1;
  for (uint32_t i = 0; i < count; ++i) {
    transmission *= 1 - f.rgba[i].a;
    if (f.back[i] > f.z[i]) {
      ++intervals;
      EXPECT_EQ(f.shader[i], DEEP_BOUNDED_ATMOSPHERE_NATIVE_SHADER);
    }
  }
  EXPECT_EQ(intervals, 2u);
  EXPECT_NEAR(transmission, expf(-.15f * 8), 1e-6f);
  const uint64_t source = deep_bounded_rgb_source_index(
      f.binding.raw, 0, 1, count, DeepBoundedSourceKind::VOLUME, 9);
  ASSERT_LT(source, count);
  EXPECT_EQ(f.shader[source], DEEP_BOUNDED_ATMOSPHERE_NATIVE_SHADER);
  EXPECT_GT(f.rgba[source].r, 0);
  EXPECT_EQ(f.status, 0u);
}

TEST(AtmosphereSunDeep, absent_scatter_does_not_create_point)
{
  AtmosphereDeepFixture f;
  EXPECT_FLOAT_EQ(atmosphere_deep_capture_segment(
                      f.kg.get(), &f.state, 8, make_float3(.1f), one_float3(), nullptr),
                  0.0f);
  EXPECT_EQ(f.status, 0u);
  EXPECT_EQ(f.header & DEEP_BOUNDED_COUNT_MASK, 1u);
  EXPECT_NE(f.shader[0], DEEP_BOUNDED_ATMOSPHERE_SHADER);
}

TEST(AtmosphereSunDeep, terminal_scatter_precedes_surface_at_same_depth)
{
  AtmosphereDeepFixture f;
  const float anchor = atmosphere_deep_capture_segment(
      f.kg.get(), &f.state, 8, make_float3(.1f), one_float3(), nullptr, 8);
  ASSERT_GT(anchor, 0.0f);
  DeepCaptureRecord surface = {};
  surface.z = surface.z_back = 9;
  surface.alpha = 1;
  surface.object = 0;
  surface.shader = 123;
  ASSERT_TRUE(
      deep_bounded_append(f.kg.get(), &f.state, DeepBoundedSourceKind::POINT, surface, 9, false));
  int scatter_index = -1, surface_index = -1;
  for (uint32_t i = 0; i < (f.header & DEEP_BOUNDED_COUNT_MASK); ++i) {
    if (f.shader[i] == DEEP_BOUNDED_ATMOSPHERE_SHADER)
      scatter_index = int(i);
    if (f.shader[i] == 123)
      surface_index = int(i);
  }
  EXPECT_GE(scatter_index, 0);
  EXPECT_GT(surface_index, scatter_index);
  EXPECT_EQ(f.status, 0u);
}

TEST(AtmosphereSunDeep, append_failure_keeps_existing_error_status)
{
  AtmosphereDeepFixture f;
  f.header = 0; /* Invalid native camera population, not a valid empty sample. */
  EXPECT_FLOAT_EQ(atmosphere_deep_capture_segment(
                      f.kg.get(), &f.state, 8, make_float3(.1f), one_float3(), nullptr, 0),
                  0.0f);
  EXPECT_NE(f.status & DEEP_BOUNDED_RANGE, 0u);
  EXPECT_FLOAT_EQ(f.rgba[0].r, 0.0f);
}

CCL_NAMESPACE_END
