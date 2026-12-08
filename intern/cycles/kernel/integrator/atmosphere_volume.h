/* SPDX-FileCopyrightText: 2026 Blender Authors
 *
 * SPDX-License-Identifier: Apache-2.0 */

#pragma once
#include "kernel/closure/volume_util.h"
#include "kernel/film/atmosphere_passes.h"
#include "kernel/integrator/atmosphere_volume_estimator.h"
#include "kernel/integrator/atmosphere_volume_field.h"
#include "kernel/integrator/atmosphere_volume_medium.h"
#include "kernel/integrator/path_state.h"

#include "kernel/types.h"

#include "util/math.h"
#include "util/projection.h"

CCL_NAMESPACE_BEGIN

/* External facade: caller-facing camera-segment orchestration only. */
/* Shared medium inputs for deterministic optics and camera-sampled scatter evaluation. */
struct AtmosphereCameraMedium {
  float density;
  float camera_visibility;
  float3 extinction;
  float3 scatter_color;
};

ccl_device_inline bool atmosphere_volume_camera_segment_enabled(KernelGlobals kg,
                                                                ConstIntegratorState state)
{
  if (!kernel_data.atmosphere_volume.enabled) {
    return false;
  }

  if (kernel_data.atmosphere_volume.camera_visibility <= 0.0f) {
    return false;
  }

  if ((INTEGRATOR_STATE(state, path, visibility) & PATH_RAY_VISIBILITY_CAMERA) == 0) {
    return false;
  }

  if (INTEGRATOR_STATE(state, path, flag) & PATH_RAY_DEEP_VOLUME_OPTICAL) {
    return false;
  }

  return INTEGRATOR_STATE(state, path, bounce) == 0;
}

ccl_device_inline bool atmosphere_volume_camera_medium(KernelGlobals kg,
                                                        ccl_private AtmosphereCameraMedium *medium)
{
  medium->density = max(kernel_data.atmosphere_volume.density, 0.0f);
  const float attenuation = max(kernel_data.atmosphere_volume.attenuation, 0.0f);
  medium->camera_visibility = clamp(
      kernel_data.atmosphere_volume.camera_visibility, 0.0f, 1.0f);

  const float4 color4 = kernel_data.atmosphere_volume.color;
  medium->scatter_color = clamp(make_float3(color4.x, color4.y, color4.z),
                                zero_float3(),
                                one_float3());

  const float4 attenuation_color4 = kernel_data.atmosphere_volume.attenuation_color;
  const float3 attenuation_color = clamp(make_float3(attenuation_color4.x,
                                                     attenuation_color4.y,
                                                     attenuation_color4.z),
                                         zero_float3(),
                                         one_float3());

  medium->extinction = atmosphere_volume_medium_extinction(
      medium->density, attenuation, attenuation_color);
  const bool has_density_program = kernel_data.atmosphere_volume.density_program_shader !=
                                   SHADER_NONE;
  return (has_density_program || reduce_max(medium->extinction) > 0.0f) &&
         medium->camera_visibility > 0.0f;
}

struct AtmosphereCameraMix {
  float3 fog;
  float3 incoming;
  float clear;
};

ccl_device_inline AtmosphereCameraMix atmosphere_volume_camera_mix(const float3 optical_depth,
                                                                  const float camera_visibility)
{
  const float clear = 1.0f - camera_visibility;
  const float3 fog = camera_visibility * exp(-optical_depth);
  return {fog, clear + fog, clear};
}

ccl_device_inline float3 atmosphere_volume_camera_mix_transmittance(
    const AtmosphereCameraMix mix, const float3 segment_transmittance)
{
  return (mix.clear + mix.fog * segment_transmittance) / mix.incoming;
}

ccl_device_inline float atmosphere_volume_camera_segment_length(ConstIntegratorState state,
                                                                const float segment_end)
{
  const float segment_start = INTEGRATOR_STATE(state, ray, tmin);
  return segment_end - segment_start;
}

ccl_device_inline float3 atmosphere_volume_evaluate_camera_optical_depth(
    KernelGlobals kg,
    IntegratorState state,
    const ccl_private AtmosphereCameraMedium *medium,
    const float segment_length)
{
  if (kernel_data.atmosphere_volume.density_program_shader == SHADER_NONE) {
    return medium->extinction * segment_length;
  }
  const float3 ray_D = INTEGRATOR_STATE(state, ray, D);
  const float3 segment_P = INTEGRATOR_STATE(state, ray, P) +
                           ray_D * INTEGRATOR_STATE(state, ray, tmin);
  return atmosphere_volume_integrate_camera_optical_depth(
      kg, state, segment_P, ray_D, INTEGRATOR_STATE(state, ray, time), segment_length);
}

ccl_device_inline float3 atmosphere_volume_camera_transmittance(
    KernelGlobals kg, IntegratorState state, const float segment_length)
{
  AtmosphereCameraMedium medium;
  if (!atmosphere_volume_camera_segment_enabled(kg, state) ||
      (INTEGRATOR_STATE(state, path, flag) & PATH_RAY_SHADOW_CATCHER_BACKGROUND) ||
      !(segment_length > 0.0f) || !isfinite_safe(segment_length) ||
      !atmosphere_volume_camera_medium(kg, &medium))
  {
    return one_float3();
  }
  const float3 optical_depth = atmosphere_volume_evaluate_camera_optical_depth(
      kg, state, &medium, segment_length);
  const float3 transmittance = exp(-optical_depth);
  if (medium.camera_visibility == 1.0f) {
    return transmittance;
  }

  const float3 prefix = INTEGRATOR_STATE(state, path, atmosphere_optical_depth);
  return atmosphere_volume_camera_mix_transmittance(
      atmosphere_volume_camera_mix(prefix, medium.camera_visibility), transmittance);
}

ccl_device_inline float3 atmosphere_volume_commit_camera_segment(
    KernelGlobals kg,
    IntegratorState state,
    ccl_global float *ccl_restrict render_buffer,
    const ccl_private AtmosphereCameraMedium *medium,
    const ccl_private AtmosphereCameraDensityIntegral *density_integral,
    const float3 optical_depth,
    const float segment_length)
{
  const uint32_t path_flag = INTEGRATOR_STATE(state, path, flag);
  /* Catcher clones participate in the shadow ratio, while the original path owns the AOV. */
  const bool write_alpha = kernel_data.film.pass_atmosphere != PASS_UNUSED &&
                           !(path_flag & PATH_RAY_SHADOW_CATCHER_PASS);
  const Spectrum throughput = INTEGRATOR_STATE(state, path, throughput);
  float3 throughput_scale = exp(-optical_depth);
  float3 scatter_weight = one_float3();
  float alpha_weight = 0.0f;
  if (medium->camera_visibility < 1.0f) {
    /* Incoming throughput already includes the clear/fog mixture of the preceding segments.
     * Divide it out before applying the continued mixture or adding new fog scatter. */
    const float3 prefix = INTEGRATOR_STATE(state, path, atmosphere_optical_depth);
    const AtmosphereCameraMix mix = atmosphere_volume_camera_mix(prefix,
                                                                 medium->camera_visibility);
    throughput_scale = atmosphere_volume_camera_mix_transmittance(mix, throughput_scale);
    scatter_weight = mix.fog / mix.incoming;
    if (write_alpha) {
      const Spectrum clear_throughput = safe_divide_color(throughput,
                                                         rgb_to_spectrum(mix.incoming));
      alpha_weight = average(clear_throughput) * medium->camera_visibility *
                     expf(-average(prefix));
    }
    INTEGRATOR_STATE_WRITE(state, path, atmosphere_optical_depth) = prefix + optical_depth;
  }
  else if (write_alpha) {
    alpha_weight = average(throughput);
  }
  if (write_alpha) {
    const float alpha = alpha_weight * (1.0f - expf(-average(optical_depth)));
    film_write_atmosphere_camera_contribution(kg, state, alpha, render_buffer);
  }
  /* Background lights are distant too; only Sun enables the Sun candidate path. */
  if (kernel_data.integrator.num_distant_lights > kernel_data.integrator.num_background_lights) {
    atmosphere_volume_enqueue_delivery_scatter<true>(kg,
                                                     state,
                                                     render_buffer,
                                                     segment_length,
                                                     medium->density,
                                                     medium->extinction,
                                                     medium->scatter_color,
                                                     scatter_weight,
                                                     density_integral,
                                                     (uint)INTEGRATOR_STATE(state, path, sample));
  }
  else {
    atmosphere_volume_enqueue_delivery_scatter<false>(kg,
                                                      state,
                                                      render_buffer,
                                                      segment_length,
                                                      medium->density,
                                                      medium->extinction,
                                                      medium->scatter_color,
                                                      scatter_weight,
                                                      density_integral,
                                                      (uint)INTEGRATOR_STATE(state, path, sample));
  }

  /* Camera scattering starts with the incoming throughput. Attenuate Beauty after enqueueing. */
  INTEGRATOR_STATE_WRITE(state, path, throughput) = throughput *
                                                  rgb_to_spectrum(throughput_scale);
  return throughput_scale;
}

/* Keep the procedural workspace out of the uniform fog path. All camera-distance samples in
 * the segment use one stratified optical-depth integral. */
ccl_device_noinline float3 atmosphere_volume_process_procedural_camera_segment(
    KernelGlobals kg,
    IntegratorState state,
    ccl_global float *ccl_restrict render_buffer,
    const ccl_private AtmosphereCameraMedium *medium,
    const float segment_length)
{
  const float3 ray_D = INTEGRATOR_STATE(state, ray, D);
  const float3 segment_P = INTEGRATOR_STATE(state, ray, P) +
                           ray_D * INTEGRATOR_STATE(state, ray, tmin);
  AtmosphereCameraDensityIntegral integral;
  atmosphere_volume_prepare_camera_density(kg,
                                           state,
                                           segment_P,
                                           ray_D,
                                           INTEGRATOR_STATE(state, ray, time),
                                           segment_length,
                                           &integral);
  const float3 optical_depth = atmosphere_volume_camera_optical_depth(
      kg, &integral, segment_length);
  return atmosphere_volume_commit_camera_segment(
      kg, state, render_buffer, medium, &integral, optical_depth, segment_length);
}

#if __DEEP_BOUNDED_POLICY__ > 0
ccl_device_noinline void atmosphere_deep_capture_before_absorption(KernelGlobals kg,
                                                                  IntegratorState state,
                                                                  const float length)
{
  AtmosphereCameraMedium medium;
  if (!(length > 0.0f) || !deep_bounded_camera_chain(kg, state) ||
      !atmosphere_volume_camera_segment_enabled(kg, state) ||
      !atmosphere_volume_camera_medium(kg, &medium))
  {
    return;
  }
  float3 fog_fraction = one_float3();
  if (medium.camera_visibility < 1.0f) {
    const AtmosphereCameraMix mix = atmosphere_volume_camera_mix(
        INTEGRATOR_STATE(state, path, atmosphere_optical_depth), medium.camera_visibility);
    fog_fraction = mix.fog / mix.incoming;
  }
  if (kernel_data.atmosphere_volume.density_program_shader == SHADER_NONE) {
    atmosphere_deep_capture_segment(kg, state, length, medium.extinction, fog_fraction, nullptr);
    return;
  }
  const float3 direction = INTEGRATOR_STATE(state, ray, D);
  const float3 start = INTEGRATOR_STATE(state, ray, P) +
                       direction * INTEGRATOR_STATE(state, ray, tmin);
  AtmosphereCameraDensityIntegral integral;
  atmosphere_volume_prepare_camera_density(
      kg, state, start, direction, INTEGRATOR_STATE(state, ray, time), length, &integral);
  atmosphere_deep_capture_segment(kg, state, length, medium.extinction, fog_fraction, &integral);
}
#endif

ccl_device_inline float3 atmosphere_volume_process_camera_segment(
    KernelGlobals kg,
    IntegratorState state,
    ccl_global float *ccl_restrict render_buffer,
    const float segment_length)
{
  AtmosphereCameraMedium medium;
  if (!atmosphere_volume_camera_segment_enabled(kg, state) ||
      (INTEGRATOR_STATE(state, path, flag) & PATH_RAY_SHADOW_CATCHER_BACKGROUND) ||
      !(segment_length > 0.0f) || !isfinite_safe(segment_length) ||
      !atmosphere_volume_camera_medium(kg, &medium))
  {
    return one_float3();
  }
  if (kernel_data.atmosphere_volume.density_program_shader != SHADER_NONE) {
    return atmosphere_volume_process_procedural_camera_segment(
        kg, state, render_buffer, &medium, segment_length);
  }
  return atmosphere_volume_commit_camera_segment(
      kg, state, render_buffer, &medium, nullptr, medium.extinction * segment_length, segment_length);
}

CCL_NAMESPACE_END
