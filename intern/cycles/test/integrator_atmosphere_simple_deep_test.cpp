/* SPDX-FileCopyrightText: 2026 Blender Authors
 *
 * SPDX-License-Identifier: Apache-2.0 */

#define __KERNEL_CPU__
#define __DEEP_BOUNDED_POLICY__ 2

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
inline uint32_t atomicOr(uint32_t *p, const uint32_t value)
{
  const uint32_t before = *p;
  *p |= value;
  return before;
}
#include "kernel/integrator/deep_bounded_records.h"
}  // namespace

#include "kernel/integrator/atmosphere_volume_field.h"
#include "kernel/integrator/deep_bounded_capture.h"

/* Keep this policy body separate from the renderer's CPU ISA/policy variants. */
#pragma push_macro("CCL_NAMESPACE_BEGIN")
#pragma push_macro("CCL_NAMESPACE_END")
#undef CCL_NAMESPACE_BEGIN
#undef CCL_NAMESPACE_END
#define CCL_NAMESPACE_BEGIN \
  namespace ccl { \
  namespace atmosphere_simple_deep_test {
#define CCL_NAMESPACE_END \
  } \
  }
#include "kernel/integrator/atmosphere_volume_deep.h"
#pragma pop_macro("CCL_NAMESPACE_END")
#pragma pop_macro("CCL_NAMESPACE_BEGIN")

CCL_NAMESPACE_BEGIN
using namespace atmosphere_simple_deep_test;
namespace {
struct SimpleFogFixture {
  float z[DEEP_BOUNDED_K] = {}, back[DEEP_BOUNDED_K] = {}, alpha[DEEP_BOUNDED_K] = {};
  uint32_t object[DEEP_BOUNDED_K] = {}, shader[DEEP_BOUNDED_K] = {};
  uint32_t normal[DEEP_BOUNDED_K] = {};
  uint32_t header = DEEP_BOUNDED_VALID, status = 0;
  DeepBoundedBinding binding = {};
  KernelGlobalsCPU base;
  Profiler profiler;
  std::unique_ptr<ThreadKernelGlobalsCPU> kg;
  IntegratorStateCPU state = {};

  SimpleFogFixture()
  {
    binding.packet.root_capacity = 1;
    binding.packet.status_ptr = reinterpret_cast<uint64_t>(&status);
    binding.packet_device = 1;
    binding.headers = reinterpret_cast<uint64_t>(&header);
    binding.raw = {reinterpret_cast<uint64_t>(z),
                   reinterpret_cast<uint64_t>(back),
                   reinterpret_cast<uint64_t>(alpha),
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

  uint32_t count() const
  {
    return header & DEEP_BOUNDED_COUNT_MASK;
  }
};
}  // namespace

TEST(AtmosphereSimpleDeep, zero_density_program_does_not_invent_a_colour_source)
{
  SimpleFogFixture f;
  f.kg->data.atmosphere_volume.density_program_shader = 0;
  AtmosphereCameraDensityIntegral integral = {};
  integral.step_size = 1.0f;
  atmosphere_deep_capture_segment(
      f.kg.get(), &f.state, 8.0f, zero_float3(), one_float3(), &integral);
  EXPECT_EQ(f.status, 0u);
  EXPECT_EQ(f.count(), 0u);
}

TEST(AtmosphereSimpleDeep, real_absorption_keeps_a_zero_coverage_interval)
{
  SimpleFogFixture f;
  atmosphere_deep_capture_segment(
      f.kg.get(), &f.state, 8.0f, make_float3(1e-10f), one_float3(), nullptr);
  ASSERT_EQ(f.status, 0u);
  ASSERT_EQ(f.count(), 1u);
  EXPECT_EQ(f.alpha[0], 0.0f);
  EXPECT_EQ(f.z[0], 1.0f);
  EXPECT_EQ(f.back[0], 9.0f);
  EXPECT_TRUE(deep_bounded_mature_eligible(f.object[0]));
  EXPECT_EQ(f.shader[0], DEEP_BOUNDED_ATMOSPHERE_SHADER);
  DeepCaptureRecord native = {};
  float transmission = 1;
  EXPECT_FALSE(deep_bounded_take_atmosphere_overlap(
      f.kg.get(), &f.state, 1.0f, 9.0f, native, transmission));
}

TEST(AtmosphereSimpleDeep, valid_scatter_retains_an_existing_interval_without_a_point)
{
  SimpleFogFixture f;
  atmosphere_deep_capture_segment(
      f.kg.get(), &f.state, 8.0f, zero_float3(), one_float3(), nullptr, 4.0f);
  ASSERT_EQ(f.status, 0u);
  ASSERT_EQ(f.count(), 1u);
  EXPECT_LT(f.z[0], f.back[0]);
  EXPECT_EQ(f.alpha[0], 0.0f);
  EXPECT_TRUE(deep_bounded_mature_eligible(f.object[0]));
}

TEST(AtmosphereSimpleDeep, mixed_native_interval_cannot_be_taken_twice)
{
  SimpleFogFixture f;
  f.kg->data.kernel_features |= KERNEL_FEATURE_VOLUME;
  DeepCaptureRecord native = {};
  native.z = 1;
  native.z_back = 9;
  native.alpha = .2f;
  native.object = DEEP_BOUNDED_NONSURFACE | DEEP_BOUNDED_ELIGIBLE;
  ASSERT_TRUE(deep_bounded_append(
      f.kg.get(), &f.state, DeepBoundedSourceKind::VOLUME, native, native.z_back, false));
  atmosphere_deep_capture_segment(
      f.kg.get(), &f.state, 8.0f, make_float3(.04f), one_float3(), nullptr);
  ASSERT_EQ(f.status, 0u);
  ASSERT_GT(f.count(), 0u);
  EXPECT_EQ(f.shader[0], DEEP_BOUNDED_ATMOSPHERE_NATIVE_SHADER);
  float transmission = 1;
  EXPECT_FALSE(deep_bounded_take_atmosphere_overlap(
      f.kg.get(), &f.state, 1.0f, 9.0f, native, transmission));
}

CCL_NAMESPACE_END
