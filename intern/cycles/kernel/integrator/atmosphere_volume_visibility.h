/* SPDX-FileCopyrightText: 2026 Blender Authors
 *
 * SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include "kernel/film/atmosphere_passes.h"
#include "kernel/integrator/atmosphere_volume_light.h"
#include "kernel/integrator/state_flow.h"
#include "kernel/integrator/state_util.h"

CCL_NAMESPACE_BEGIN

/* Queue a standard Cycles shadow path for one already-evaluated atmosphere product. The atmosphere
 * estimator never marches or copies a volume stack here: this is surface/transparent-shadow
 * visibility only, not a volume bounce. */
ccl_device_inline void atmosphere_volume_enqueue_visibility(
    KernelGlobals kg,
    IntegratorState state,
    ccl_global float *ccl_restrict render_buffer,
    const ccl_private LightSample *ccl_restrict ls,
    const float3 P,
    const float ray_time,
    const float3 scatter_rgb,
    const bool is_constant_light_shader,
    const float deep_anchor)
{
  if (is_zero(scatter_rgb)) {
    return;
  }

  Ray shadow_ray ccl_optional_struct_init;
  if (!atmosphere_volume_light_sample_shadow_ray(ls, P, ray_time, &shadow_ray)) {
    if (is_constant_light_shader) {
      film_write_atmosphere_accumulator_scatter(kg, state, scatter_rgb, ls->group, render_buffer, deep_anchor);
    }
    return;
  }

  if (is_constant_light_shader && (ls->shader & SHADER_CAST_SHADOW) == 0) {
    film_write_atmosphere_accumulator_scatter(kg, state, scatter_rgb, ls->group, render_buffer, deep_anchor);
    return;
  }

  const DeviceKernel next_kernel = is_constant_light_shader ?
                                       DEVICE_KERNEL_INTEGRATOR_INTERSECT_SHADOW :
                                       DEVICE_KERNEL_INTEGRATOR_SHADE_LIGHT_NEE;
  if (is_constant_light_shader) {
    shadow_ray.tmax = atmosphere_volume_shadow_end(shadow_ray.tmax);
  }
  IntegratorShadowState shadow_state = integrator_shadow_path_init(
      kg, state, next_kernel, false, true);
#if __DEEP_BOUNDED_POLICY__ == 3
  if (deep_bounded_active(kg)) {
    INTEGRATOR_STATE_WRITE(shadow_state, shadow_path, deep_bounded_anchor_z) = deep_anchor;
  }
#endif
  integrator_state_write_shadow_ray(shadow_state, &shadow_ray);
  integrator_state_write_shadow_ray_self(shadow_state, &shadow_ray);

#ifdef __VOLUME__
  /* Do not copy the camera path's volume stack. Atmosphere single scatter owns its analytic
   * light-side transmittance; Cycles only supplies geometry/transparent-shadow visibility here. */
  if (kernel_data.kernel_features & KERNEL_FEATURE_VOLUME) {
    const VolumeStack empty_volume = {OBJECT_NONE, SHADER_NONE};
    integrator_state_write_shadow_volume_stack(shadow_state, 0, empty_volume);
  }
#endif

  const Spectrum scatter = rgb_to_spectrum(scatter_rgb);
  const Spectrum throughput = INTEGRATOR_STATE(state, path, throughput) * scatter;
  if (!(kernel_data.kernel_features & KERNEL_FEATURE_LIGHT_TREE)) {
    INTEGRATOR_STATE_WRITE(shadow_state, shadow_path, bsdf_eval_average) = average(scatter);
  }
  INTEGRATOR_STATE_WRITE(shadow_state, shadow_path, render_pixel_index) = INTEGRATOR_STATE(
      state, path, render_pixel_index);
  INTEGRATOR_STATE_WRITE(shadow_state, shadow_path, rng_offset) = INTEGRATOR_STATE(
      state, path, rng_offset);
  INTEGRATOR_STATE_WRITE(shadow_state, shadow_path, rng_pixel) = INTEGRATOR_STATE(
      state, path, rng_pixel);
  INTEGRATOR_STATE_WRITE(shadow_state, shadow_path, sample) = INTEGRATOR_STATE(
      state, path, sample);
  INTEGRATOR_STATE_WRITE(shadow_state, shadow_path, visibility) = INTEGRATOR_STATE(
      state, path, visibility);
  INTEGRATOR_STATE_WRITE(shadow_state, shadow_path, flag) = INTEGRATOR_STATE(state, path, flag) |
                                                           PATH_RAY_ATMOSPHERE;
  INTEGRATOR_STATE_WRITE(shadow_state, shadow_path, bounce) = INTEGRATOR_STATE(state, path, bounce);
  INTEGRATOR_STATE_WRITE(shadow_state, shadow_path, transparent_bounce) = INTEGRATOR_STATE(
      state, path, transparent_bounce);
  INTEGRATOR_STATE_WRITE(shadow_state, shadow_path, volume_bounds_bounce) = 0;
  INTEGRATOR_STATE_WRITE(shadow_state, shadow_path, throughput) = throughput;
  INTEGRATOR_STATE_WRITE(shadow_state, shadow_path, lightgroup) = ls->group + 1;
  if (kernel_data.integrator.light_flags & KERNEL_INTEGRATOR_SHADOW_COLOR) {
    INTEGRATOR_STATE_WRITE(shadow_state, shadow_path, unshadowed_throughput) = throughput;
  }
}

CCL_NAMESPACE_END
