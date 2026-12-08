/* SPDX-FileCopyrightText: 2026 Blender Authors
 *
 * SPDX-License-Identifier: Apache-2.0 */

#include "testing/testing.h"

#include "kernel/integrator/atmosphere_volume_light.h"
#include "kernel/integrator/atmosphere_volume_sampling.h"
#include "util/hash.h"

#include <cfloat>
#include <cmath>
#include <limits>

CCL_NAMESPACE_BEGIN

TEST(AtmosphereSun, stable_fallbacks_preserve_small_arguments)
{
  for (int i = 0; i <= 800; ++i) {
    const float x = -std::pow(10.0f, -40.0f + float(i) * 0.05f);
    const float expected = float(std::expm1(double(x)));
    EXPECT_NEAR(atmosphere_volume_expm1_fallback(x),
                expected,
                std::max(std::abs(expected) * 1e-5f, std::numeric_limits<float>::denorm_min()));
    if (x > -1.0f) {
      for (float v : {x, -x}) {
        const float ref = float(std::log1p(double(v)));
        EXPECT_NEAR(atmosphere_volume_log1p_fallback(v),
                    ref,
                    std::max(std::abs(ref) * 1e-5f, std::numeric_limits<float>::denorm_min()));
      }
    }
  }
  EXPECT_FLOAT_EQ(atmosphere_volume_expm1_fallback(-INFINITY), -1.0f);
  EXPECT_TRUE(std::isinf(atmosphere_volume_log1p_fallback(-1.0f)));
  EXPECT_TRUE(std::isinf(atmosphere_volume_log1p_fallback(INFINITY)));
  EXPECT_TRUE(std::isnan(atmosphere_volume_log1p_fallback(-2.0f)));
}

TEST(AtmosphereSun, nonzero_jitter_can_reach_mixture_endpoint)
{
  const auto distribution = atmosphere_volume_sun_distance_distribution(8.0f, .1f, true);
  const float jitter = uint_to_float_excl(512u);
  ASSERT_GT(jitter, 0.0f);
  const float u = (4.0f + jitter) * (1.0f / 8.0f);
  ASSERT_FLOAT_EQ(u, .5f);
  EXPECT_FLOAT_EQ(atmosphere_volume_sun_sample_distance(distribution, u), 0.0f);
}

TEST(AtmosphereSun, prepared_samples_match_native_static_and_motion_sun)
{
  KernelGlobalsCPU base;
  KernelLight lights[1] = {};
  KernelObject objects[1] = {};
  float rotation[] = {0, 0, 0, 1, 0, .70710678f, 0, .70710678f};
  lights[0].type = LIGHT_SUN;
  lights[0].co = make_float3(0, 0, 1);
  lights[0].object_id = 0;
  lights[0].shader_id = SHADER_CAST_SHADOW;
  lights[0].sun.eval_fac = 2.0f;
  objects[0].lightgroup = 7;
  base.lights = {lights, 1};
  base.objects = {objects, 1};
  base.light_motion = {rotation, 8};
  Profiler profiler;
  ThreadKernelGlobalsCPU kg(base, nullptr, profiler, 0);
  for (int motion : {0, 2 | LIGHT_MOTION_SUN}) {
    lights[0].motion_descriptor = motion;
    for (float time : {0.0f, .5f, 1.0f}) {
      for (float angle : {0.0f, .009180432f, .3f}) {
        lights[0].sun.one_minus_cosangle = 1.0f - cosf(.5f * angle);
        AtmospherePreparedSun prepared;
        ASSERT_TRUE(atmosphere_volume_prepare_sun(&kg, lights, 0, time, &prepared));
        for (int i = 0; i < 16; ++i) {
          const float2 rand = make_float2(float(i) / 16, float(15 - i) / 16);
          LightSample native = {}, reused = {};
          ASSERT_TRUE((light_sample<false, true>(
              &kg, 0, rand, zero_float3(), zero_float3(), time, 0, 0, &native)));
          atmosphere_volume_sample_prepared_sun(prepared, rand, &reused);
          EXPECT_EQ(native.D, reused.D);
          EXPECT_EQ(native.Ng, reused.Ng);
          EXPECT_EQ(native.P, reused.P);
          EXPECT_FLOAT_EQ(native.pdf, reused.pdf);
          EXPECT_FLOAT_EQ(native.eval_fac, reused.eval_fac);
          EXPECT_FLOAT_EQ(native.t, reused.t);
          EXPECT_EQ(native.shader, reused.shader);
          EXPECT_EQ(native.object, reused.object);
          EXPECT_EQ(native.group, reused.group);
          EXPECT_EQ(native.prim, reused.prim);
        }
      }
    }
  }
}

TEST(AtmosphereSun, stratified_upper_endpoint_stays_finite)
{
  for (const int samples : {1, 2, 4, 8, 16, 64}) {
    const float u = (float(samples - 1) + uint_to_float_excl(~0u)) / float(samples);
    for (const float length : {200.0f, FLT_MAX}) {
      for (const bool mixture : {false, true}) {
        const auto distribution = atmosphere_volume_sun_distance_distribution(
            length, .1f, mixture);
        const float distance = atmosphere_volume_sun_sample_distance(distribution, u);
        EXPECT_TRUE(std::isfinite(distance));
        EXPECT_GE(distance, 0.0f);
        EXPECT_LE(distance, length);
        EXPECT_TRUE(std::isfinite(atmosphere_volume_sun_log_inverse_pdf(distribution, distance)));
      }
    }
  }
}

TEST(AtmosphereSun, zero_reference_is_uniform_and_has_full_support)
{
  const auto distribution = atmosphere_volume_sun_distance_distribution(7.0f, 0.0f, true);
  for (const float u : {0.0f, .125f, .5f, .75f}) {
    const float distance = atmosphere_volume_sun_sample_distance(distribution, u);
    EXPECT_FLOAT_EQ(distance, 7.0f * u);
    EXPECT_NEAR(
        std::exp(atmosphere_volume_sun_log_inverse_pdf(distribution, distance)), 7.0, 1e-5);
  }
}

TEST(AtmosphereSun, mixture_pdf_integrates_to_one)
{
  /* Independent Simpson integration of the published PDF, including both
   * mixture components even at distances sampled by the other component. */
  constexpr int intervals = 8192;
  for (const float rate : {.000001f, .8f, 10.0f}) {
    const auto distribution = atmosphere_volume_sun_distance_distribution(6.0f, rate, true);
    double integral = 0.0;
    for (int i = 0; i <= intervals; ++i) {
      const float distance = 6.0f * float(i) / intervals;
      const double pdf = std::exp(
          -double(atmosphere_volume_sun_log_inverse_pdf(distribution, distance)));
      integral += (i == 0 || i == intervals ? 1 : (i % 2 ? 4 : 2)) * pdf;
    }
    integral *= 6.0 / (3.0 * intervals);
    EXPECT_NEAR(integral, 1.0, 1e-5);
  }
}

TEST(AtmosphereSun, mixture_sampling_preserves_a_known_integral)
{
  constexpr int samples = 65536;
  for (const float reference : {0.0f, .05f, 2.0f}) {
    const auto distribution = atmosphere_volume_sun_distance_distribution(4.0f, reference, true);
    double mean = 0.0;
    for (int i = 0; i < samples; ++i) {
      const float u = (float(i) + .5f) / samples;
      const float distance = atmosphere_volume_sun_sample_distance(distribution, u);
      mean += std::exp(-.7 * distance +
                       double(atmosphere_volume_sun_log_inverse_pdf(distribution, distance)));
    }
    /* This reference does not use either the mixture PDF or its inverse CDF. */
    EXPECT_NEAR(mean / samples, -std::expm1(-.7 * 4.0) / .7, 1e-5);
  }
}

TEST(AtmosphereSun, colored_absorption_keeps_each_channel_integral)
{
  constexpr int samples = 65536;
  const float3 extinction = make_float3(.1f, .4f, 1.0f);
  const auto distribution = atmosphere_volume_sun_distance_distribution(10.0f, .1f, false);
  double sum[3] = {};
  for (int i = 0; i < samples; ++i) {
    const float distance = atmosphere_volume_sun_sample_distance(distribution,
                                                                 (float(i) + .5f) / samples);
    const float3 weight = atmosphere_volume_sun_homogeneous_weight(
        distribution, extinction, .1f, distance);
    sum[0] += weight.x;
    sum[1] += weight.y;
    sum[2] += weight.z;
  }
  for (int channel = 0; channel < 3; ++channel) {
    const double sigma = channel == 0 ? .1 : (channel == 1 ? .4 : 1.0);
    EXPECT_NEAR(sum[channel] / samples, .1 * -std::expm1(-sigma * 10) / sigma, 1e-5);
  }
}

TEST(AtmosphereSun, neutral_constant_weight_can_be_collapsed)
{
  const auto distribution = atmosphere_volume_sun_distance_distribution(10.0f, .1f, false);
  for (const float u : {0.0f, .25f, .75f, 1.0f}) {
    const float distance = atmosphere_volume_sun_sample_distance(distribution, u);
    const float3 weight = atmosphere_volume_sun_homogeneous_weight(
        distribution, make_float3(.1f), .1f, distance);
    EXPECT_NEAR(weight.x, -std::expm1(-1.0), 1e-6);
    EXPECT_FLOAT_EQ(weight.x, weight.y);
    EXPECT_FLOAT_EQ(weight.y, weight.z);
  }
}

CCL_NAMESPACE_END
