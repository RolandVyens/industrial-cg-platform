/* SPDX-FileCopyrightText: 2026 Blender Authors
 *
 * SPDX-License-Identifier: Apache-2.0 */

#pragma once
#include "kernel/integrator/atmosphere_volume_sampling.h"
#include "kernel/light/sample.h"

#include "kernel/types.h"

#include "util/hash.h"
#include "util/math.h"

CCL_NAMESPACE_BEGIN

/* Local-light and shadow adapter. */
struct AtmosphereLocalLightRecord {
  float3 equiangular_center;
  float equiangular_distance_floor;
  Interval<float> segment_range;
};

struct AtmosphereLocalLightSourceEvaluation {
  LightSample light_sample;
  float3 pre_emission_radiance;
  bool is_constant_light_shader;
};

struct AtmosphereLampEmission {
  float3 color;
  bool is_constant;
};

ccl_device_inline bool atmosphere_volume_light_is_eligible(KernelGlobals kg,
                                                           const ccl_global KernelLight *light,
                                                           const int object_receiver,
                                                           const uint32_t path_flag)
{
  return !(light->shader_id & SHADER_EXCLUDE_SCATTER) &&
         !((path_flag & PATH_RAY_SHADOW_CATCHER_PASS) &&
           (light->shader_id & SHADER_EXCLUDE_SHADOW_CATCHER)) &&
         light_link_object_match(kg, object_receiver, light->object_id);
}

/* Only retain Sun data used by the candidates, not the full LightParams union. */
struct AtmospherePreparedSun {
  float3 direction;
  const ccl_global KernelLight *source;
  int lamp;
  int group;
};

ccl_device_inline bool atmosphere_volume_prepare_sun(KernelGlobals kg,
                                                     const ccl_global KernelLight *light,
                                                     const int lamp,
                                                     const float time,
                                                     ccl_private AtmospherePreparedSun *prepared)
{
  LightParams params;
  light_prepare(kg, light, time, &params);
  if (!params.valid) {
    return false;
  }
  prepared->direction = params.co;
  prepared->source = light;
  prepared->lamp = lamp;
  prepared->group = object_lightgroup(kg, light->object_id);
  return true;
}

ccl_device_inline void atmosphere_volume_sample_prepared_sun(
    const ccl_private AtmospherePreparedSun &prepared,
    const float2 rand,
    ccl_private LightSample *ls)
{
  const ccl_global KernelLight *light = prepared.source;
  ls->type = LIGHT_SUN;
  ls->shader = light->shader_id;
  ls->object = light->object_id;
  ls->prim = prepared.lamp;
  ls->group = prepared.group;
  /* Match sun_light_sample, with the time-dependent direction prepared once. */
  float unused;
  ls->Ng = sample_uniform_cone(
      prepared.direction, light->sun.one_minus_cosangle, rand, &unused, &ls->pdf);
  ls->P = ls->Ng;
  ls->D = -ls->Ng;
  ls->t = FLT_MAX;
  ls->eval_fac = light->sun.eval_fac;
}

ccl_device_inline AtmosphereLampEmission atmosphere_volume_lamp_emission(KernelGlobals kg,
                                                                         const int lamp)
{
  Spectrum eval ccl_optional_struct_init;
  const int shader_id = kernel_data_fetch(lights, lamp).shader_id;
  const bool is_constant = light_sample_shader_eval_nee_constant(kg, shader_id, lamp, true, eval);
  return {spectrum_to_rgb(eval), is_constant};
}

#define ATMOSPHERE_VOLUME_SAMPLE_PDF_CUTOFF 1e-8f
#define ATMOSPHERE_VOLUME_SHADOW_RAY_EPSILON 1e-4f

ccl_device_inline bool atmosphere_volume_supported_local_light_type(const LightType type)
{
  return type == LIGHT_POINT || type == LIGHT_SPOT || type == LIGHT_AREA;
}

ccl_device_inline float2 atmosphere_volume_light_surface_rotation(const int lamp,
                                                                  const uint pixel_index,
                                                                  const uint sample_index,
                                                                  const uint render_seed)
{
  const uint seed = hash_uint4(pixel_index, sample_index, (uint)lamp, render_seed);
  return make_float2(uint_to_float_excl(hash_uint2(seed, 0u)),
                     uint_to_float_excl(hash_uint2(seed, 1u)));
}

ccl_device_inline float2 atmosphere_volume_light_surface_sample(const int node_index,
                                                                const float2 rotation)
{
  const int index = node_index + 1;
  const float x = atmosphere_volume_radical_inverse(index, 2) + rotation.x;
  const float y = atmosphere_volume_radical_inverse(index, 3) + rotation.y;
  return make_float2(x - floorf(x), y - floorf(y));
}

ccl_device_inline bool atmosphere_volume_evaluate_local_light_source(
    KernelGlobals kg,
    const int lamp,
    const int light_sample_seed,
    const float2 rotation,
    const float3 P,
    const float time,
    const int shader_flags,
    const uint32_t path_flag,
    const ccl_private AtmosphereLampEmission &emission,
    ccl_private AtmosphereLocalLightSourceEvaluation *ccl_restrict evaluation)
{
  const float2 rand_light = atmosphere_volume_light_surface_sample(light_sample_seed, rotation);
  LightSample ls ccl_optional_struct_init;
  /* Linking, enabled state and lamp type were checked when preparing the sampling interval. */
  if (!light_sample<false, true>(
          kg, lamp, rand_light, P, zero_float3(), time, shader_flags, path_flag, &ls))
  {
    return false;
  }
  if (!atmosphere_volume_supported_local_light_type((LightType)ls.type) || ls.eval_fac <= 0.0f ||
      (ls.shader & SHADER_EXCLUDE_SCATTER))
  {
    return false;
  }

  if (!(ls.pdf > ATMOSPHERE_VOLUME_SAMPLE_PDF_CUTOFF) || !isfinite_safe(ls.pdf)) {
    return false;
  }

  evaluation->light_sample = ls;
  evaluation->pre_emission_radiance = emission.color * (ls.eval_fac / ls.pdf);
  evaluation->is_constant_light_shader = emission.is_constant;
  return true;
}

ccl_device_inline bool atmosphere_volume_build_local_light_record(
    KernelGlobals kg,
    const int lamp,
    const float3 ray_P,
    const float3 ray_D,
    const float segment_length,
    const float time,
    const int object_receiver,
    const uint32_t path_flag,
    ccl_private AtmosphereLocalLightRecord *ccl_restrict record)
{
  const ccl_global KernelLight *klight = &kernel_data_fetch(lights, lamp);
  const LightType type = (LightType)klight->type;
  if (!atmosphere_volume_supported_local_light_type(type)) {
    return false;
  }

  if (!atmosphere_volume_light_is_eligible(kg, klight, object_receiver, path_flag)) {
    return false;
  }

  LightParams params;
  light_prepare(kg, klight, time, &params, false, true);
  if (!params.valid)
    return false;
  record->equiangular_center = params.co;
  /* The inverse-square peak is spread over a finite emitter. Use the source radius in the distance
   * proposal so near-axis rays do not concentrate their samples at a point singularity. The
   * original light evaluation, visibility and both Monte Carlo PDFs still apply. */
  record->equiangular_distance_floor = (type == LIGHT_AREA) ? 0.0f : params.spot.radius;
  record->segment_range = {0.0f, segment_length};

  if (type == LIGHT_SPOT) {
    /* The native finite-emitter cone assumes orthogonal transform columns. Sample the full
     * segment under shear and let the actual light shader determine its support. */
    if (params.spot.atmosphere_has_shear) {
      return true;
    }
    return spot_light_valid_ray_segment(kg, &params, ray_P, ray_D, &record->segment_range) &&
           !record->segment_range.is_empty();
  }

  if (type == LIGHT_AREA) {
    /* Keep the distance proposal finite on the emitter center axis without changing the
     * independently sampled Area source or its PDF. Use an equivalent-disk RMS radius, clamped
     * to the light's thinner half-extent for elongated emitters. */
    const float area = safe_divide(1.0f, fabsf(params.area.invarea));
    const float rms_disk_radius = sqrtf(0.5f * M_1_PI_F * area);
    const float half_min_extent = 0.5f * min(params.area.len_u, params.area.len_v);
    record->equiangular_distance_floor = min(rms_disk_radius, half_min_extent);
    return area_light_valid_ray_segment(
               &params.area, ray_P - params.co, ray_D, &record->segment_range) &&
           !record->segment_range.is_empty();
  }

  kernel_assert(type == LIGHT_POINT);
  return !record->segment_range.is_empty();
}

struct AtmosphereEquiangularDistribution {
  float delta;
  float closest_distance;
  float theta_a;
  float theta_b;
};

ccl_device_inline AtmosphereEquiangularDistribution atmosphere_volume_equiangular_distribution(
    const float3 ray_P, const float3 ray_D, const ccl_private AtmosphereLocalLightRecord &record)
{
  const float3 to_light = record.equiangular_center - ray_P;
  const float delta = dot(to_light, ray_D);
  const float distance = max(len(to_light - ray_D * delta), record.equiangular_distance_floor);
  if (UNLIKELY(distance == 0.0f)) {
    return {delta, distance, 0.0f, 0.0f};
  }
  return {delta,
          distance,
          atan2f(record.segment_range.min - delta, distance),
          atan2f(record.segment_range.max - delta, distance)};
}

ccl_device_inline float atmosphere_volume_equiangular_sample_distance(
    const ccl_private AtmosphereEquiangularDistribution &distribution,
    const ccl_private Interval<float> &range,
    const float xi,
    ccl_private float *pdf)
{
  const float theta_d = distribution.theta_b - distribution.theta_a;
  if (UNLIKELY(theta_d < 1e-6f)) {
    *pdf = safe_divide(1.0f, range.max - range.min);
    return mix(range.min, range.max, xi);
  }

  const float closest_distance = distribution.closest_distance;
  const float t_ = closest_distance *
                   tanf((xi * distribution.theta_b) + (1.0f - xi) * distribution.theta_a);
  *pdf = closest_distance / (theta_d * (closest_distance * closest_distance + t_ * t_));
  return clamp(distribution.delta + t_, range.min, range.max);
}

ccl_device_inline bool atmosphere_volume_light_sample_shadow_ray(
    const ccl_private LightSample *ccl_restrict ls,
    const float3 P,
    const float ray_time,
    ccl_private Ray *ccl_restrict shadow_ray)
{
  shadow_ray->P = P;
  const bool cast_shadow = (ls->shader & SHADER_CAST_SHADOW) != 0;
  shadow_ray->tmin = cast_shadow ? ATMOSPHERE_VOLUME_SHADOW_RAY_EPSILON : FLT_MAX;

  if (ls->t == FLT_MAX) {
    shadow_ray->D = ls->D;
    shadow_ray->tmax = ls->t;
  }
  else {
    shadow_ray->D = ls->P - P;
    shadow_ray->D = safe_normalize_len(shadow_ray->D, &shadow_ray->tmax);
    if (!(shadow_ray->tmax > 0.0f) || !isfinite_safe(shadow_ray->tmax)) {
      return false;
    }
    /* Keep a valid interval for nearby lights, including those that still need shader evaluation. */
    const float epsilon = min(ATMOSPHERE_VOLUME_SHADOW_RAY_EPSILON, 0.25f * shadow_ray->tmax);
    shadow_ray->tmin = cast_shadow ? epsilon : FLT_MAX;
  }

  shadow_ray->time = ray_time;
  shadow_ray->self.object = OBJECT_NONE;
  shadow_ray->self.prim = PRIM_NONE;
  shadow_ray->self.light_object = ls->object;
  shadow_ray->self.light_prim = ls->prim;
  shadow_ray->dP = differential_zero_compact();
  shadow_ray->dD = differential_zero_compact();
  return true;
}

ccl_device_inline float atmosphere_volume_shadow_end(const float distance)
{
  if (distance == FLT_MAX) {
    return distance;
  }
  return distance - min(ATMOSPHERE_VOLUME_SHADOW_RAY_EPSILON, 0.25f * distance);
}

CCL_NAMESPACE_END
