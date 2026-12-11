/* SPDX-FileCopyrightText: 2026 Blender Authors
 *
 * SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include "kernel/integrator/atmosphere_volume_field.h"
#include "kernel/integrator/deep_bounded_capture.h"

CCL_NAMESPACE_BEGIN

#if __DEEP_BOUNDED_POLICY__ > 0
/* The per-channel weights describe the clear and fogged parts of the already
 * accumulated incoming Beauty throughput. Their sum at distance zero is one. */
struct AtmosphereDeepTransmission {
  float3 clear_weight;
  float3 fog_weight;
  float3 extinction;
  const ccl_private AtmosphereCameraDensityIntegral *density;
};

ccl_device_inline float3 atmosphere_deep_optical_depth(
    KernelGlobals kg, const ccl_private AtmosphereDeepTransmission &medium, const float t)
{
  return medium.density ? atmosphere_volume_camera_optical_depth(kg, medium.density, t) :
                          medium.extinction * t;
}

ccl_device_inline float atmosphere_deep_prefix(
    const ccl_private AtmosphereDeepTransmission &medium, const float3 depth)
{
  return reduce_add(medium.clear_weight + medium.fog_weight * exp(-depth));
}

ccl_device_inline bool atmosphere_deep_append_interval(KernelGlobals kg,
                                                       IntegratorState state,
                                                       const ccl_private Ray &ray,
                                                       const float a,
                                                       const float b,
                                                       const float transmission,
                                                       const ccl_private DeepCaptureRecord *native,
                                                       const float native_fraction,
                                                       const bool simple_source)
{
  DeepCaptureRecord record = {};
  record.z = deep_bounded_ray_depth(kg, ray.P, ray.D, ray.tmin + a);
  record.z_back = deep_bounded_ray_depth(kg, ray.P, ray.D, ray.tmin + b);
  record.alpha = deep_bounded_surface_alpha(kg, state, transmission, 0.0f);
  record.object = native ? native->object : DEEP_BOUNDED_NONSURFACE;
  if (native) {
    record.shader = native->shader;
#  if __DEEP_BOUNDED_POLICY__ == 3
    /* Preserve the native medium boundary after mature chains clear eligibility.
     * Pure fog and native-plus-fog must not become one ordinary interval. */
    record.shader = DEEP_BOUNDED_ATMOSPHERE_NATIVE_SHADER;
    for (int c = 0; c < 3; ++c) {
      record.rgb[c] = native_fraction * native->rgb[c];
    }
#  endif
  }
#  if __DEEP_BOUNDED_POLICY__ == 2
  /* Simple's colour eligibility is not the signature of an unclaimed native volume. */
  record.shader = native ? DEEP_BOUNDED_ATMOSPHERE_NATIVE_SHADER : DEEP_BOUNDED_ATMOSPHERE_SHADER;
  if (simple_source) {
    record.object |= DEEP_BOUNDED_ELIGIBLE;
  }
#  endif
  (void)native_fraction;
  if (record.alpha == 0.0f && !native && !simple_source) {
    return true;
  }
  return deep_bounded_append(
      kg, state, DeepBoundedSourceKind::VOLUME, record, record.z_back, false);
}

ccl_device_inline float atmosphere_deep_append_scatter_point(KernelGlobals kg,
                                                             IntegratorState state,
                                                             const ccl_private Ray &ray,
                                                             const float distance)
{
  DeepCaptureRecord point = {};
  point.z = point.z_back = deep_bounded_ray_depth(kg, ray.P, ray.D, ray.tmin + distance);
  point.object = DEEP_BOUNDED_NONSURFACE | DEEP_BOUNDED_ELIGIBLE;
  point.shader = DEEP_BOUNDED_ATMOSPHERE_SHADER;
  return deep_bounded_append(kg, state, DeepBoundedSourceKind::POINT, point, point.z, false) ?
             point.z :
             0.0f;
}

ccl_device_noinline float atmosphere_deep_capture_segment(
    KernelGlobals kg,
    IntegratorState state,
    const float segment_length,
    const float3 extinction,
    const float3 fog_fraction,
    const ccl_private AtmosphereCameraDensityIntegral *density,
    const float scatter_distance = -1.0f)
{
  if (!deep_bounded_camera_chain(kg, state)) {
    return 0.0f;
  }

  Ray ray;
  integrator_state_read_ray(state, &ray);
  const float3 incoming = max(spectrum_to_rgb(INTEGRATOR_STATE(state, path, throughput)),
                              zero_float3());
  const float total = reduce_add(incoming);
  if (!(total > 0.0f) || !isfinite_safe(total)) {
    return 0.0f;
  }
  const float3 normalized = incoming / total;
  const AtmosphereDeepTransmission medium{
      normalized * (one_float3() - fog_fraction), normalized * fog_fraction, extinction, density};

  DeepCaptureRecord native = {};
  float native_transmission = 1.0f;
  const bool overlaps_native = (kernel_data.kernel_features & KERNEL_FEATURE_VOLUME) &&
                               deep_bounded_take_atmosphere_overlap(
                                   kg,
                                   state,
                                   deep_bounded_ray_depth(kg, ray.P, ray.D, ray.tmin),
                                   deep_bounded_ray_depth(
                                       kg, ray.P, ray.D, ray.tmin + segment_length),
                                   native,
                                   native_transmission);
  const float native_depth = !overlaps_native           ? 0.0f :
                             native_transmission > 0.0f ? -logf(native_transmission) :
                                                          FLT_MAX;
  const float native_opacity = 1.0f - native_transmission;

  const bool has_point = __DEEP_BOUNDED_POLICY__ == 3 && isfinite_safe(scatter_distance) &&
                         scatter_distance >= 0.0f && scatter_distance <= segment_length;
  constexpr int max_refinement = 4;
  constexpr float absolute_error = 1e-3f;
  float anchor = 0.0f;
  if (has_point && scatter_distance == 0.0f) {
    anchor = atmosphere_deep_append_scatter_point(kg, state, ray, scatter_distance);
    if (!(anchor > 0.0f)) {
      return 0.0f;
    }
  }
  float a = 0.0f;
  float3 tau_a = zero_float3();
  float prefix_a = 1.0f;
  for (int step = 0; step < (density ? ATMOSPHERE_VOLUME_FIELD_STEPS : 1); ++step) {
    const float base_end = density && step + 1 < ATMOSPHERE_VOLUME_FIELD_STEPS ?
                               min(float(step + 1) * density->step_size, segment_length) :
                               segment_length;
    float b = base_end;
    float deferred[max_refinement];
    int remaining = 0;
    while (a < base_end) {
      if (has_point && a < scatter_distance && scatter_distance < b) {
        deferred[remaining++] = b;
        b = scatter_distance;
      }
      const float3 tau_b = atmosphere_deep_optical_depth(kg, medium, b);
      const float3 delta = max(tau_b - tau_a, zero_float3());
      const bool has_clear = reduce_max(medium.clear_weight) > 0.0f;
      const float spread = reduce_max(delta) - (has_clear ? 0.0f : reduce_min(delta));
      const float middle = a + (b - a) * 0.5f;
      /* In each density cell, log(prefix) is a log-sum-exp. Its second derivative
       * is bounded by the squared rate range. Bound the Beer interpolation gap
       * without a second density evaluation. */
      const float error_bound = prefix_a * min(1.0f, spread * spread * 0.125f);
      if (error_bound > absolute_error && remaining < max_refinement && middle > a && middle < b) {
        deferred[remaining++] = b;
        b = middle;
        continue;
      }
      const float prefix_b = atmosphere_deep_prefix(medium, tau_b);
      const float conditional = prefix_a > 0.0f ? deep_bounded_unit(prefix_b / prefix_a) : 1.0f;
      const float native_part = (b - a) / segment_length;
      const float native_interval_depth = native_depth * native_part;
      const float native_fraction = native_opacity > 0.0f ?
                                        expf(-native_depth * (a / segment_length)) *
                                            -expm1f(-native_interval_depth) / native_opacity :
                                        native_part;
      bool simple_source = false;
#  if __DEEP_BOUNDED_POLICY__ == 2
      /* Retain a real interval for Simple's existing zero-coverage colour summary.
       * A program can be zero everywhere; its mere existence is not extinction.
       * Conversely, a real scatter candidate can lie between the optical samples. */
      const bool has_extinction = (delta.x > 0.0f && medium.fog_weight.x > 0.0f) ||
                                  (delta.y > 0.0f && medium.fog_weight.y > 0.0f) ||
                                  (delta.z > 0.0f && medium.fog_weight.z > 0.0f);
      const bool has_scatter = isfinite_safe(scatter_distance) && scatter_distance >= a &&
                               scatter_distance <= segment_length &&
                               (scatter_distance < b || b == segment_length);
      simple_source = has_extinction || has_scatter;
#  endif
      if (!atmosphere_deep_append_interval(kg,
                                           state,
                                           ray,
                                           a,
                                           b,
                                           conditional * expf(-native_interval_depth),
                                           overlaps_native ? &native : nullptr,
                                           native_fraction,
                                           simple_source))
      {
        return 0.0f;
      }
      if (has_point && b == scatter_distance) {
        anchor = atmosphere_deep_append_scatter_point(kg, state, ray, b);
        if (!(anchor > 0.0f)) {
          return 0.0f;
        }
      }
      a = b;
      tau_a = tau_b;
      prefix_a = prefix_b;
      if (remaining) {
        b = deferred[--remaining];
      }
    }
  }
  return anchor;
}
#endif

CCL_NAMESPACE_END
