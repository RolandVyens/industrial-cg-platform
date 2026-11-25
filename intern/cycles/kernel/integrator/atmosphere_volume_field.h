/* SPDX-FileCopyrightText: 2026 Blender Authors
 *
 * SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include "kernel/geom/shader_data.h"
#include "kernel/integrator/atmosphere_volume_medium.h"
#include "kernel/integrator/surface_shader.h"

#include "kernel/types.h"
#include "kernel/util/colorspace.h"

#include "util/hash.h"
#include "util/math.h"

CCL_NAMESPACE_BEGIN

static constexpr int ATMOSPHERE_VOLUME_FIELD_STEPS = 8;
static_assert(ATMOSPHERE_VOLUME_FIELD_STEPS > 0 && ATMOSPHERE_VOLUME_FIELD_STEPS <= 16);

/* Private frame-static field result. It has no geometry, VolumeStack, or continuation identity. */
struct AtmosphereFieldSample {
  float density;
  float3 color;
};

struct AtmosphereCameraDensityIntegral {
  float density_prefix[ATMOSPHERE_VOLUME_FIELD_STEPS + 1];
  float step_size;
};

ccl_device_inline bool atmosphere_volume_field_value_is_finite(const float3 value)
{
  return isfinite_safe(value.x) && isfinite_safe(value.y) && isfinite_safe(value.z);
}

ccl_device_noinline bool atmosphere_volume_eval_field_program(KernelGlobals kg,
                                                              IntegratorState state,
                                                              const int shader,
                                                              const float3 P,
                                                              const float3 ray_D,
                                                              const float ray_time,
                                                              ccl_private float3 *value)
{
  *value = zero_float3();
  if (shader == SHADER_NONE) {
    return false;
  }

  Spectrum program_value = zero_spectrum();
  if (!surface_shader_constant_emission(kg, shader, &program_value)) {
    ShaderDataTinyStorage program_sd_storage = {};
    ccl_private ShaderData *program_sd = AS_SHADER_DATA(&program_sd_storage);
    shader_setup_from_sample(kg,
                             program_sd,
                             P,
                             -ray_D,
                             -ray_D,
                             shader,
                             OBJECT_NONE,
                             PRIM_NONE,
                             0.0f,
                             0.0f,
                             0.0f,
                             ray_time,
                             false,
                             false);
    surface_shader_eval<KERNEL_FEATURE_NODE_MASK_SURFACE_LIGHT>(kg,
                                                                state,
                                                                program_sd,
                                                                nullptr,
                                                                PATH_RAY_VISIBILITY_NONE,
                                                                PATH_RAY_EMISSION |
                                                                    PATH_RAY_TERMINATE);
    if (program_sd->flag & SD_CACHE_MISS) {
      return false;
    }
    program_value = (program_sd->flag & SD_EMISSION) ? program_sd->closure_emission_background :
                                                       zero_spectrum();
  }

  const float3 program_rgb = spectrum_to_rgb(program_value);
  if (!atmosphere_volume_field_value_is_finite(program_rgb)) {
    return false;
  }
  *value = program_rgb;
  return true;
}

ccl_device_inline bool atmosphere_volume_eval_field_density(KernelGlobals kg,
                                                            IntegratorState state,
                                                            const float3 P,
                                                            const float3 ray_D,
                                                            const float ray_time,
                                                            ccl_private float *density)
{
  *density = max(kernel_data.atmosphere_volume.density, 0.0f);
  const int density_program_shader = kernel_data.atmosphere_volume.density_program_shader;
  if (density_program_shader == SHADER_NONE) {
    return true;
  }

  float3 density_value;
  if (!atmosphere_volume_eval_field_program(
          kg, state, density_program_shader, P, ray_D, ray_time, &density_value))
  {
    *density = 0.0f;
    return false;
  }
  *density = max(density_value.x, 0.0f);
  return true;
}

ccl_device_inline bool atmosphere_volume_eval_field_color(KernelGlobals kg,
                                                          IntegratorState state,
                                                          const float3 P,
                                                          const float3 ray_D,
                                                          const float ray_time,
                                                          ccl_private float3 *color)
{
  const float4 color4 = kernel_data.atmosphere_volume.color;
  *color = clamp(make_float3(color4.x, color4.y, color4.z), zero_float3(), one_float3());
  const int color_program_shader = kernel_data.atmosphere_volume.color_program_shader;
  if (color_program_shader == SHADER_NONE) {
    return true;
  }

  float3 color_value;
  if (!atmosphere_volume_eval_field_program(
          kg, state, color_program_shader, P, ray_D, ray_time, &color_value))
  {
    *color = zero_float3();
    return false;
  }
  *color = clamp(color_value, zero_float3(), one_float3());
  return true;
}

ccl_device_inline bool atmosphere_volume_eval_field(KernelGlobals kg,
                                                    IntegratorState state,
                                                    const float3 P,
                                                    const float3 ray_D,
                                                    const float ray_time,
                                                    ccl_private AtmosphereFieldSample *sample)
{
  if (!atmosphere_volume_eval_field_density(kg, state, P, ray_D, ray_time, &sample->density) ||
      !atmosphere_volume_eval_field_color(kg, state, P, ray_D, ray_time, &sample->color))
  {
    sample->density = 0.0f;
    sample->color = zero_float3();
    return false;
  }

  return true;
}

ccl_device_inline uint atmosphere_volume_optical_seed(KernelGlobals kg, ConstIntegratorState state)
{
  return hash_uint4(kernel_data.integrator.seed,
                    INTEGRATOR_STATE(state, path, rng_pixel),
                    INTEGRATOR_STATE(state, path, sample),
                    __float_as_uint(INTEGRATOR_STATE(state, ray, tmin)));
}

ccl_device_inline float3 atmosphere_volume_optical_depth_from_density(
    KernelGlobals kg, const float density_integral, const float segment_length)
{
  const float attenuation = max(kernel_data.atmosphere_volume.attenuation, 0.0f);
  const float4 color = kernel_data.atmosphere_volume.attenuation_color;
  const float3 attenuation_color = clamp(
      make_float3(color.x, color.y, color.z), zero_float3(), one_float3());
  const float3 attenuation_extinction = atmosphere_volume_medium_extinction(
      0.0f, attenuation, attenuation_color);
  return max(make_float3(density_integral) + attenuation_extinction * segment_length,
             zero_float3());
}

ccl_device_inline void atmosphere_volume_prepare_camera_density(
    KernelGlobals kg,
    IntegratorState state,
    const float3 ray_P,
    const float3 ray_D,
    const float ray_time,
    const float segment_length,
    ccl_private AtmosphereCameraDensityIntegral *integral)
{
  const uint seed = atmosphere_volume_optical_seed(kg, state);
  const float step_size = segment_length / float(ATMOSPHERE_VOLUME_FIELD_STEPS);
  integral->step_size = step_size;
  integral->density_prefix[0] = 0.0f;
  for (int step = 0; step < ATMOSPHERE_VOLUME_FIELD_STEPS; step++) {
    const float jitter = uint_to_float_excl(hash_uint2(seed, uint(step)));
    const float distance = (float(step) + jitter) * step_size;
    float density = 0.0f;
    atmosphere_volume_eval_field_density(
        kg, state, ray_P + ray_D * distance, ray_D, ray_time, &density);
    integral->density_prefix[step + 1] = integral->density_prefix[step] + density * step_size;
  }
}

ccl_device_inline float3 atmosphere_volume_camera_optical_depth(
    KernelGlobals kg,
    const ccl_private AtmosphereCameraDensityIntegral *integral,
    const float distance)
{
  const float step = clamp(
      safe_divide(distance, integral->step_size), 0.0f, float(ATMOSPHERE_VOLUME_FIELD_STEPS));
  const int index = min(int(step), ATMOSPHERE_VOLUME_FIELD_STEPS - 1);
  const float density_integral = mix(
      integral->density_prefix[index], integral->density_prefix[index + 1], step - float(index));
  return atmosphere_volume_optical_depth_from_density(kg, density_integral, distance);
}

ccl_device_inline float3 atmosphere_volume_integrate_optical_depth(KernelGlobals kg,
                                                                   IntegratorState state,
                                                                   const float3 ray_P,
                                                                   const float3 ray_D,
                                                                   const float ray_time,
                                                                   const float segment_length)
{
  if (!(segment_length > 0.0f) || !isfinite_safe(segment_length)) {
    return zero_float3();
  }

  const int density_program_shader = kernel_data.atmosphere_volume.density_program_shader;
  if (density_program_shader == SHADER_NONE) {
    const float density = max(kernel_data.atmosphere_volume.density, 0.0f);
    return atmosphere_volume_optical_depth_from_density(kg, density * segment_length, segment_length);
  }

  const uint seed = atmosphere_volume_optical_seed(kg, state);
  const float step_size = segment_length / float(ATMOSPHERE_VOLUME_FIELD_STEPS);
  float density_integral = 0.0f;
  for (int step = 0; step < ATMOSPHERE_VOLUME_FIELD_STEPS; step++) {
    const float jitter = uint_to_float_excl(hash_uint2(seed, uint(step)));
    const float distance = (float(step) + jitter) * step_size;
    float density = 0.0f;
    atmosphere_volume_eval_field_density(
        kg, state, ray_P + ray_D * distance, ray_D, ray_time, &density);
    density_integral += density * step_size;
  }

  return atmosphere_volume_optical_depth_from_density(kg, density_integral, segment_length);
}

ccl_device_inline float3
atmosphere_volume_integrate_camera_optical_depth(KernelGlobals kg,
                                                 IntegratorState state,
                                                 const float3 ray_P,
                                                 const float3 ray_D,
                                                 const float ray_time,
                                                 const float segment_length)
{
  return atmosphere_volume_integrate_optical_depth(
      kg, state, ray_P, ray_D, ray_time, segment_length);
}

CCL_NAMESPACE_END
