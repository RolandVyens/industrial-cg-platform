/* SPDX-FileCopyrightText: 2026 Blender Authors
 *
 * SPDX-License-Identifier: Apache-2.0 */

#pragma once
#include "kernel/closure/volume_util.h"
#include "kernel/film/atmosphere_passes.h"
#include "kernel/integrator/path_state.h"
#include "kernel/integrator/atmosphere_volume_field.h"
#include "kernel/integrator/atmosphere_volume_estimator.h"
#include "kernel/integrator/atmosphere_volume_medium.h"

#include "kernel/types.h"

#include "util/math.h"
#include "util/projection.h"

CCL_NAMESPACE_BEGIN

/* External facade: caller-facing camera-segment orchestration only. */
struct AtmosphereCameraSegment {
  float3 throughput_scale;
  float alpha;
};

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

ccl_device_inline AtmosphereCameraSegment atmosphere_volume_eval_camera_segment_optics(
    const ccl_private AtmosphereCameraMedium *medium,
    const float segment_length)
{
  AtmosphereCameraSegment segment;
  segment.throughput_scale = one_float3();
  segment.alpha = 0.0f;

  if (!(segment_length > 0.0f) || !isfinite_safe(segment_length)) {
    return segment;
  }

  const float3 transmittance = atmosphere_volume_medium_transmittance(medium->extinction,
                                                                       segment_length);

  segment.throughput_scale = (1.0f - medium->camera_visibility) +
                             medium->camera_visibility * transmittance;
  segment.alpha = medium->camera_visibility * atmosphere_volume_medium_scalar_opacity(
                                                  medium->extinction, segment_length);

  return segment;
}

ccl_device_inline AtmosphereCameraSegment atmosphere_volume_eval_camera_optical_depth(
    const ccl_private AtmosphereCameraMedium *medium, const float3 optical_depth)
{
  AtmosphereCameraSegment segment;
  segment.throughput_scale = one_float3();
  segment.alpha = 0.0f;

  const float3 transmittance = exp(-max(optical_depth, zero_float3()));
  segment.throughput_scale = (1.0f - medium->camera_visibility) +
                             medium->camera_visibility * transmittance;
  segment.alpha = medium->camera_visibility *
                  (1.0f - expf(-average(max(optical_depth, zero_float3()))));
  return segment;
}

ccl_device_inline float atmosphere_volume_camera_segment_length(ConstIntegratorState state,
                                                                const float segment_end)
{
  const float segment_start = INTEGRATOR_STATE(state, ray, tmin);
  return segment_end - segment_start;
}

ccl_device_inline AtmosphereCameraSegment atmosphere_volume_evaluate_camera_segment(
    KernelGlobals kg,
    IntegratorState state,
    const ccl_private AtmosphereCameraMedium *medium,
    const float segment_length)
{
  if (kernel_data.atmosphere_volume.density_program_shader == SHADER_NONE) {
    return atmosphere_volume_eval_camera_segment_optics(medium, segment_length);
  }
  const float3 ray_D = INTEGRATOR_STATE(state, ray, D);
  const float3 segment_P = INTEGRATOR_STATE(state, ray, P) +
                           ray_D * INTEGRATOR_STATE(state, ray, tmin);
  const float3 optical_depth = atmosphere_volume_integrate_camera_optical_depth(
      kg, state, segment_P, ray_D, INTEGRATOR_STATE(state, ray, time), segment_length);
  return atmosphere_volume_eval_camera_optical_depth(medium, optical_depth);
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
  return atmosphere_volume_evaluate_camera_segment(kg, state, &medium, segment_length)
      .throughput_scale;
}

ccl_device_inline float3 atmosphere_volume_commit_camera_segment(
    KernelGlobals kg,
    IntegratorState state,
    ccl_global float *ccl_restrict render_buffer,
    const ccl_private AtmosphereCameraMedium *medium,
    const ccl_private AtmosphereCameraDensityIntegral *density_integral,
    const AtmosphereCameraSegment segment,
    const float segment_length)
{
  const uint32_t path_flag = INTEGRATOR_STATE(state, path, flag);
  /* Camera initialization counts the sample. Each visible segment of the original path
   * contributes radiance and opacity, including continuations through transparent surfaces. */
  if (!(path_flag & PATH_RAY_SHADOW_CATCHER_PASS)) {
    film_write_atmosphere_camera_contribution(kg, state, segment.alpha, render_buffer);
    atmosphere_volume_enqueue_delivery_scatter(kg,
                                                state,
                                                render_buffer,
                                                segment_length,
                                                medium->density,
                                                medium->extinction,
                                                medium->scatter_color,
                                                medium->camera_visibility,
                                                density_integral,
                                                (uint)INTEGRATOR_STATE(state, path, sample));
  }

  /* Camera scattering starts with the incoming throughput. Attenuate Beauty after enqueueing. */
  INTEGRATOR_STATE_WRITE(state, path, throughput) *= rgb_to_spectrum(segment.throughput_scale);
  return segment.throughput_scale;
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
  const AtmosphereCameraSegment segment = atmosphere_volume_eval_camera_optical_depth(
      medium, atmosphere_volume_camera_optical_depth(kg, &integral, segment_length));
  return atmosphere_volume_commit_camera_segment(
      kg, state, render_buffer, medium, &integral, segment, segment_length);
}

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
  const AtmosphereCameraSegment segment = atmosphere_volume_eval_camera_segment_optics(
      &medium, segment_length);
  return atmosphere_volume_commit_camera_segment(
      kg, state, render_buffer, &medium, nullptr, segment, segment_length);
}

CCL_NAMESPACE_END
