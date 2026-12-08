/* SPDX-FileCopyrightText: 2026 Blender Authors
 *
 * SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include "util/math.h"

CCL_NAMESPACE_BEGIN

/* Scoped stable fallbacks for the argument domains used below. Keep the rounded
 * addition observable: fast-math must not cancel the log1p correction. */
ccl_device_inline float atmosphere_volume_expm1_fallback(const float x)
{
  if (fabsf(x) <= 0.0625f) {
    return x * (1.0f +
                x * (0.5f + x * (1.0f / 6.0f +
                                 x * (1.0f / 24.0f + x * (1.0f / 120.0f + x * (1.0f / 720.0f))))));
  }
#ifdef __KERNEL_METAL__
  return metal::exp(x) - 1.0f;
#else
  return expf(x) - 1.0f;
#endif
}

ccl_device_inline float atmosphere_volume_log1p_fallback(const float x)
{
  if (x > FLT_MAX) {
    return x;
  }
  volatile float rounded_u = 1.0f + x;
  const float u = rounded_u;
  if (u == 1.0f) {
    return x;
  }
#ifdef __KERNEL_METAL__
  return metal::log(u) * (x / (u - 1.0f));
#else
  return logf(u) * (x / (u - 1.0f));
#endif
}

ccl_device_inline float atmosphere_volume_expm1(const float x)
{
#if defined(__KERNEL_METAL__)
  return atmosphere_volume_expm1_fallback(x);
#elif defined(__KERNEL_ONEAPI__)
  return sycl::expm1(x);
#else
  return expm1f(x);
#endif
}

ccl_device_inline float atmosphere_volume_log1p(const float x)
{
#if defined(__KERNEL_METAL__)
  return atmosphere_volume_log1p_fallback(x);
#elif defined(__KERNEL_ONEAPI__)
  return sycl::log1p(x);
#else
  return log1pf(x);
#endif
}

ccl_device_inline float atmosphere_volume_radical_inverse(int value, const int base)
{
  float result = 0.0f;
  const float inv_base = 1.0f / (float)base;
  float fraction = inv_base;

  while (value > 0) {
    const int digit = value % base;
    result += (float)digit * fraction;
    value /= base;
    fraction *= inv_base;
  }

  return min(result, 0.99999994f);
}

/* A Sun has no finite emitter position for equiangular distance sampling. Keep the
 * proposal separate from the actual RGB medium, including for procedural density. */
struct AtmosphereSunDistanceDistribution {
  float length;
  float rate;
  float optical_depth;
  float mass;
  bool mixture;
};

ccl_device_inline AtmosphereSunDistanceDistribution atmosphere_volume_sun_distance_distribution(
    const float length, const float rate, const bool mixture)
{
  /* The reference is only a proposal, not a density bound. An unusable procedural
   * reference has the valid uniform proposal as its continuous fallback. */
  const float valid_rate = rate > 0.0f && isfinite_safe(rate) ? rate : 0.0f;
  const float depth = valid_rate * length;
  return {length, valid_rate, depth, -atmosphere_volume_expm1(-depth), mixture};
}

ccl_device_inline float atmosphere_volume_sun_sample_distance(
    const ccl_private AtmosphereSunDistanceDistribution &distribution, float u)
{
  /* Adding a stratum to an exclusive hash value can round up to one. */
  u = clamp(u, 0.0f, 0.99999994f);
  if (!(distribution.mass > 0.0f)) {
    return u * distribution.length;
  }
  if (distribution.mixture) {
    if (u < 0.5f) {
      return (2.0f * u) * distribution.length;
    }
    u = min(2.0f * u - 1.0f, 0.99999994f);
  }
  const float depth = -atmosphere_volume_log1p(-u * distribution.mass);
  /* Use normalized distance for thin media instead of overflowing 1/rate.
   * An overflowing optical length still has a finite exponential sample. */
  const float distance = isfinite_safe(distribution.optical_depth) ?
                             (depth / distribution.optical_depth) * distribution.length :
                             depth / distribution.rate;
  return min(distance, distribution.length);
}

ccl_device_inline float atmosphere_volume_sun_log_inverse_pdf(
    const ccl_private AtmosphereSunDistanceDistribution &distribution, const float distance)
{
  const float log_length = logf(distribution.length);
  if (!(distribution.mass > 0.0f)) {
    return log_length;
  }
  const float log_exp_pdf = logf(distribution.rate) - logf(distribution.mass) -
                            distribution.rate * distance;
  if (!distribution.mixture) {
    return -log_exp_pdf;
  }
  /* Full mixture PDF, including when its exponential component was not sampled.
   * Log-sum-exp avoids both 1/L underflow and rate*L overflow. */
  const float relative = log_exp_pdf + log_length;
  const float log_scaled_pdf = relative > 0.0f ?
                                   relative + atmosphere_volume_log1p(expf(-relative)) - M_LN2_F :
                                   atmosphere_volume_log1p(expf(relative)) - M_LN2_F;
  return log_length - log_scaled_pdf;
}

ccl_device_inline float3 atmosphere_volume_sun_homogeneous_weight(
    const ccl_private AtmosphereSunDistanceDistribution &distribution,
    const float3 extinction,
    const float density,
    const float distance)
{
  if (!(distribution.mass > 0.0f)) {
    return make_float3(density * distribution.length);
  }
  /* Density <= rate in a homogeneous medium. Cancel the proposal exponential
   * before evaluating either a tiny PDF or an underflowing RGB transmittance. */
  return ((density / distribution.rate) * distribution.mass) *
         exp(-(extinction - make_float3(distribution.rate)) * distance);
}

CCL_NAMESPACE_END
