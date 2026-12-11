/* SPDX-FileCopyrightText: 2026 Blender Authors
 *
 * SPDX-License-Identifier: Apache-2.0 */

#pragma once
#include "kernel/closure/volume_util.h"
#include "kernel/integrator/atmosphere_volume_deep.h"
#include "kernel/integrator/atmosphere_volume_field.h"
#include "kernel/integrator/atmosphere_volume_light.h"
#include "kernel/integrator/atmosphere_volume_light_bounds.h"
#include "kernel/integrator/atmosphere_volume_medium.h"
#include "kernel/integrator/atmosphere_volume_visibility.h"

#include "kernel/types.h"

#include "util/math.h"

CCL_NAMESPACE_BEGIN

/* Distance/product/visibility integration. */
struct AtmosphereLightVolumeContext {
  float segment_length;
  float density;
  float3 extinction;
  float3 scatter_color;
  float anisotropy;
  float3 ray_P;
  float3 ray_D;
  float ray_time;
  uint32_t path_flag;
  int object_receiver;
  int shader_flags;
  uint pixel_index;
};

ccl_device_inline AtmosphereLightVolumeContext
atmosphere_volume_make_light_volume_context(KernelGlobals kg,
                                            ConstIntegratorState state,
                                            const float segment_length,
                                            const float density,
                                            const float3 extinction,
                                            const float3 scatter_color)
{
  AtmosphereLightVolumeContext ctx;
  ctx.segment_length = segment_length;
  ctx.density = density;
  ctx.extinction = extinction;
  ctx.scatter_color = scatter_color;
  ctx.anisotropy = kernel_data.atmosphere_volume.anisotropy;
  ctx.ray_D = INTEGRATOR_STATE(state, ray, D);
  ctx.ray_P = INTEGRATOR_STATE(state, ray, P) + ctx.ray_D * INTEGRATOR_STATE(state, ray, tmin);
  ctx.ray_time = INTEGRATOR_STATE(state, ray, time);
  ctx.path_flag = INTEGRATOR_STATE(state, path, flag);
  ctx.object_receiver = kernel_data.background.object_index;
  ctx.shader_flags = SR_BSDF_HAS_TRANSMISSION;
  ctx.pixel_index = (uint)INTEGRATOR_STATE(state, path, render_pixel_index);
  return ctx;
}

/* D3 delivery path: the unfiltered per-node product is kept together until quadrature resolve. */
struct AtmosphereProductDomainNode {
  LightSample light_sample;
  float3 P;
  float3 scatter;
/* CPU policy variants share implicit copy COMDATs, so their record layout must agree.
 * GPU policy modules stay independent and keep their existing live storage. */
#if !defined(__KERNEL_GPU__) || __DEEP_BOUNDED_POLICY__ == 3
  float camera_distance;
#endif
  bool is_constant_light_shader;
  bool valid;
};

/* Keep procedural shaders and their scratch off the uniform estimator's live register path. */
ccl_device_noinline bool atmosphere_volume_eval_sample_field(
    KernelGlobals kg,
    IntegratorState state,
    const ccl_private AtmosphereLightVolumeContext *ctx,
    const ccl_private AtmosphereCameraDensityIntegral *density_integral,
    const float3 P,
    const float distance,
    const float3 light_direction,
    const float light_distance,
    const bool finite_light,
    ccl_private AtmosphereFieldSample *field,
    ccl_private float3 *camera_transmittance,
    ccl_private float3 *light_transmittance)
{
  if (!atmosphere_volume_eval_field(kg, state, P, ctx->ray_D, ctx->ray_time, field) ||
      !(field->density > 0.0f))
  {
    return false;
  }
  if (density_integral != nullptr) {
    *camera_transmittance = exp(
        -atmosphere_volume_camera_optical_depth(kg, density_integral, distance));
    if (finite_light) {
      *light_transmittance = exp(-atmosphere_volume_integrate_optical_depth(
          kg, state, P, light_direction, ctx->ray_time, light_distance));
    }
  }
  return true;
}

ccl_device_inline AtmosphereProductDomainNode atmosphere_volume_eval_product_domain_node(
    KernelGlobals kg,
    IntegratorState state,
    const ccl_private AtmosphereLightVolumeContext *ccl_restrict ctx,
    const ccl_private AtmosphereCameraDensityIntegral *density_integral,
    const ccl_private AtmosphereEquiangularDistribution &distribution,
    const ccl_private Interval<float> &range,
    const float2 rotation,
    const int lamp,
    const ccl_private AtmosphereLampEmission &emission,
    const float xi,
    const int node_index)
{
  AtmosphereProductDomainNode node;
  node.scatter = zero_float3();
  node.valid = false;

  float distance_pdf = 0.0f;
  const float distance = atmosphere_volume_equiangular_sample_distance(
      distribution, range, xi, &distance_pdf);
  if (distance_pdf <= ATMOSPHERE_VOLUME_SAMPLE_PDF_CUTOFF || !isfinite_safe(distance_pdf)) {
    return node;
  }

  const float3 P = ctx->ray_P + ctx->ray_D * distance;
  AtmosphereLocalLightSourceEvaluation source;
  if (!atmosphere_volume_evaluate_local_light_source(kg,
                                                     lamp,
                                                     node_index,
                                                     rotation,
                                                     P,
                                                     ctx->ray_time,
                                                     ctx->shader_flags,
                                                     ctx->path_flag,
                                                     emission,
                                                     &source))
  {
    return node;
  }

  float density = ctx->density;
  float3 scatter_color = ctx->scatter_color;
  float3 camera_transmittance = exp(-ctx->extinction * distance);
  const float light_distance = source.light_sample.t;
  const bool finite_light = light_distance != FLT_MAX && isfinite_safe(light_distance) &&
                            light_distance > 0.0f;
  float3 light_transmittance = finite_light ? exp(-ctx->extinction * light_distance) :
                                              one_float3();
  if (kernel_data.atmosphere_volume.density_program_shader != SHADER_NONE ||
      kernel_data.atmosphere_volume.color_program_shader != SHADER_NONE)
  {
    AtmosphereFieldSample field;
    if (!atmosphere_volume_eval_sample_field(kg,
                                             state,
                                             ctx,
                                             density_integral,
                                             P,
                                             distance,
                                             source.light_sample.D,
                                             light_distance,
                                             finite_light,
                                             &field,
                                             &camera_transmittance,
                                             &light_transmittance))
    {
      return node;
    }
    density = field.density;
    scatter_color = field.color;
  }
  const float cos_theta = clamp(dot(ctx->ray_D, source.light_sample.D), -1.0f, 1.0f);
  const float phase = atmosphere_volume_phase_basic(cos_theta, ctx->anisotropy);
  const float product_weight = safe_divide(density, distance_pdf);
  node.scatter = scatter_color * source.pre_emission_radiance * camera_transmittance *
                 light_transmittance * (phase * product_weight);
  node.light_sample = source.light_sample;
  node.P = P;
#if !defined(__KERNEL_GPU__) || __DEEP_BOUNDED_POLICY__ == 3
  node.camera_distance = distance;
#endif
  node.is_constant_light_shader = source.is_constant_light_shader;
  node.valid = true;
  return node;
}

ccl_device_inline AtmosphereProductDomainNode atmosphere_volume_eval_sun_node(
    KernelGlobals kg,
    IntegratorState state,
    const ccl_private AtmosphereLightVolumeContext *ctx,
    const ccl_private AtmosphereCameraDensityIntegral *density_integral,
    const ccl_private AtmosphereSunDistanceDistribution &distribution,
    const ccl_private AtmospherePreparedSun &prepared,
    const ccl_private AtmosphereLampEmission &emission,
    const float2 rotation,
    const float xi,
    const int node_index)
{
  AtmosphereProductDomainNode node;
  node.scatter = zero_float3();
  node.valid = false;
  const float distance = atmosphere_volume_sun_sample_distance(distribution, xi);
  const float3 P = ctx->ray_P + ctx->ray_D * distance;
  LightSample ls ccl_optional_struct_init;
  const float2 rand_light = prepared.source->sun.one_minus_cosangle > 0.0f ?
                                atmosphere_volume_light_surface_sample(node_index, rotation) :
                                zero_float2();
  atmosphere_volume_sample_prepared_sun(prepared, rand_light, &ls);
  if (!(ls.pdf > 0.0f) || !isfinite_safe(ls.pdf) || ls.eval_fac <= 0.0f) {
    return node;
  }
  float density = ctx->density;
  float3 color = ctx->scatter_color;
  if (kernel_data.atmosphere_volume.density_program_shader != SHADER_NONE ||
      kernel_data.atmosphere_volume.color_program_shader != SHADER_NONE)
  {
    AtmosphereFieldSample field;
    if (!atmosphere_volume_eval_field(kg, state, P, ctx->ray_D, ctx->ray_time, &field) ||
        !(field.density > 0.0f))
    {
      return node;
    }
    density = field.density;
    color = field.color;
  }
  float3 medium_weight;
  if (density_integral != nullptr) {
    const float3 depth = atmosphere_volume_camera_optical_depth(kg, density_integral, distance);
    const float log_weight = logf(density) +
                             atmosphere_volume_sun_log_inverse_pdf(distribution, distance);
    medium_weight = exp(make_float3(log_weight) - depth);
  }
  else {
    medium_weight = atmosphere_volume_sun_homogeneous_weight(
        distribution, ctx->extinction, density, distance);
  }
  const float phase = atmosphere_volume_phase_basic(clamp(dot(ctx->ray_D, ls.D), -1.0f, 1.0f),
                                                    ctx->anisotropy);
  /* External Sun irradiance reaches the scatter point without integrating the
   * unbounded light-side atmosphere. Native geometry/transparent shadows remain. */
  node.scatter = color * emission.color * (ls.eval_fac / ls.pdf) * medium_weight * phase;
  node.light_sample = ls;
  node.P = P;
#if !defined(__KERNEL_GPU__) || __DEEP_BOUNDED_POLICY__ == 3
  node.camera_distance = distance;
#endif
  node.is_constant_light_shader = emission.is_constant;
  node.valid = true;
  return node;
}

ccl_device_inline void atmosphere_volume_reservoir_update(
    const ccl_private AtmosphereProductDomainNode &node,
    const uint lamp_seed,
    const uint node_index,
    ccl_private AtmosphereProductDomainNode &selected,
    ccl_private float &selected_weight,
    ccl_private float &weight_sum)
{
  if (!node.valid) {
    return;
  }
  const float weight = reduce_max(fabs(node.scatter));
  if (!(weight > 0.0f) || !isfinite_safe(weight)) {
    return;
  }
  weight_sum += weight;
  const float choose = uint_to_float_excl(hash_uint3(lamp_seed, node_index, 0x72f39d83u));
  if (choose * weight_sum < weight) {
    selected = node;
    selected_weight = weight;
  }
}

ccl_device_noinline void atmosphere_volume_enqueue_delivery_scatter(
    KernelGlobals kg,
    IntegratorState state,
    ccl_global float *ccl_restrict render_buffer,
    const float segment_length,
    const float density,
    const float3 extinction,
    const float3 scatter_color,
    const float3 scatter_weight,
    const ccl_private AtmosphereCameraDensityIntegral *density_integral,
    const uint sample)
{
#if __DEEP_BOUNDED_POLICY__ > 0
  const bool capture_deep = deep_bounded_camera_chain(kg, state);
#endif
  const bool has_density_program = kernel_data.atmosphere_volume.density_program_shader !=
                                   SHADER_NONE;
  if (!(kernel_data.integrator.use_direct_light && (density > 0.0f || has_density_program) &&
        (reduce_max(extinction) > 0.0f || has_density_program) && segment_length > 0.0f &&
        reduce_max(scatter_weight) > 0.0f && kernel_data.integrator.num_lights > 0))
  {
#if __DEEP_BOUNDED_POLICY__ > 0
    if (capture_deep) {
      atmosphere_deep_capture_segment(
          kg, state, segment_length, extinction, scatter_weight, density_integral);
    }
#endif
    return;
  }

  const int num_lights = kernel_data.integrator.num_lights;

  const AtmosphereLightVolumeContext ctx = atmosphere_volume_make_light_volume_context(
      kg, state, segment_length, density, extinction, scatter_color);
  /* Evaluate the local emitters whose support overlaps this camera segment before choosing
   * visibility work. Conditional on these samples, the selected node is an unbiased estimator
   * of their visible sum. Only one shadow path is enqueued. */
  AtmosphereProductDomainNode selected ccl_optional_struct_init;
  float selected_weight = 0.0f;
  float weight_sum = 0.0f;
  const int node_count = kernel_data.atmosphere_volume.samples_per_light;
  AtmosphereLightIterator iterator = atmosphere_light_iterator(kg, num_lights);
  float3 end = zero_float3();
  if (iterator.end_node > 0) {
    end = ctx.ray_P + ctx.ray_D * segment_length;
    if (!isfinite_safe(end.x) || !isfinite_safe(end.y) || !isfinite_safe(end.z)) {
      iterator = {};
      iterator.end_lamp = num_lights;
    }
  }
  while (true) {
    const int lamp = atmosphere_light_next(kg, &iterator, ctx.ray_P, end);
    if (lamp < 0) {
      break;
    }
    const ccl_global KernelLight *light = &kernel_data_fetch(lights, lamp);
    if (light->type == LIGHT_SUN) {
      if (!atmosphere_volume_light_is_eligible(kg, light, ctx.object_receiver, ctx.path_flag)) {
        continue;
      }
      AtmospherePreparedSun prepared;
      if (!atmosphere_volume_prepare_sun(kg, light, lamp, ctx.ray_time, &prepared)) {
        continue;
      }
      const AtmosphereLampEmission emission = atmosphere_volume_lamp_emission(kg, lamp);
      const float3 reference_extinction =
          density_integral ?
              atmosphere_volume_optical_depth_from_density(
                  kg,
                  density_integral->density_prefix[ATMOSPHERE_VOLUME_FIELD_STEPS] / segment_length,
                  1.0f) :
              extinction;
      const AtmosphereSunDistanceDistribution distribution =
          atmosphere_volume_sun_distance_distribution(
              segment_length, reduce_min(reference_extinction), density_integral != nullptr);
      const bool fold_sun = density_integral == nullptr &&
                            kernel_data.atmosphere_volume.color_program_shader == SHADER_NONE &&
                            extinction.x == extinction.y && extinction.y == extinction.z &&
                            emission.is_constant &&
                            (light->sun.one_minus_cosangle == 0.0f || ctx.anisotropy == 0.0f);
      const float2 rotation =
          light->sun.one_minus_cosangle > 0.0f ?
              atmosphere_volume_light_surface_rotation(
                  lamp, ctx.pixel_index, sample, (uint)kernel_data.integrator.seed) :
              zero_float2();
      const uint lamp_seed = hash_uint3(
          (uint)kernel_data.integrator.seed, ctx.pixel_index, (uint)lamp);
      const int candidate_count = fold_sun ? 1 : node_count;
      for (int stratum = 0; stratum < candidate_count; stratum++) {
        const uint node_index = sample * node_count + stratum;
        const float jitter = uint_to_float_excl(hash_uint2(lamp_seed, node_index));
        const float xi = fold_sun ? jitter : (stratum + jitter) * (1.0f / node_count);
        AtmosphereProductDomainNode node = atmosphere_volume_eval_sun_node(kg,
                                                                           state,
                                                                           &ctx,
                                                                           density_integral,
                                                                           distribution,
                                                                           prepared,
                                                                           emission,
                                                                           rotation,
                                                                           xi,
                                                                           (int)node_index);
        if (fold_sun) {
          node.scatter *= float(node_count);
        }
        atmosphere_volume_reservoir_update(
            node, lamp_seed, node_index, selected, selected_weight, weight_sum);
      }
      continue;
    }
    AtmosphereLocalLightRecord record;
    if (!atmosphere_volume_build_local_light_record(kg,
                                                    lamp,
                                                    ctx.ray_P,
                                                    ctx.ray_D,
                                                    ctx.segment_length,
                                                    ctx.ray_time,
                                                    ctx.object_receiver,
                                                    ctx.path_flag,
                                                    &record))
    {
      continue;
    }
    const AtmosphereEquiangularDistribution distribution =
        atmosphere_volume_equiangular_distribution(ctx.ray_P, ctx.ray_D, record);
    const float2 rotation = atmosphere_volume_light_surface_rotation(
        lamp, ctx.pixel_index, sample, (uint)kernel_data.integrator.seed);
    const AtmosphereLampEmission emission = atmosphere_volume_lamp_emission(kg, lamp);
    const uint lamp_seed = hash_uint3(
        (uint)kernel_data.integrator.seed, ctx.pixel_index, (uint)lamp);
    for (int stratum = 0; stratum < node_count; stratum++) {
      const uint node_index = sample * node_count + stratum;
      const float jitter = uint_to_float_excl(hash_uint2(lamp_seed, node_index));
      const float xi = (stratum + jitter) * (1.0f / node_count);
      const AtmosphereProductDomainNode node = atmosphere_volume_eval_product_domain_node(
          kg,
          state,
          &ctx,
          density_integral,
          distribution,
          record.segment_range,
          rotation,
          lamp,
          emission,
          xi,
          (int)node_index);
      atmosphere_volume_reservoir_update(
          node, lamp_seed, node_index, selected, selected_weight, weight_sum);
    }
  }

  if (selected_weight > 0.0f && isfinite_safe(weight_sum)) {
    /* This segment's camera mixture is shared by every candidate. Apply it after selection. */
    const float3 scatter = (selected.scatter / selected_weight) * (weight_sum / node_count) *
                           scatter_weight;
    float deep_anchor = 0.0f;
#if __DEEP_BOUNDED_POLICY__ > 0
    if (capture_deep) {
      float camera_distance = -1.0f;
#  if __DEEP_BOUNDED_POLICY__ == 3
      camera_distance = selected.camera_distance;
#  elif __DEEP_BOUNDED_POLICY__ == 2
      if (!is_zero(scatter)) {
        /* Identify an existing interval, not a new Simple scattering point.
         * Reuse P so scalar GPU candidates do not gain another stored field. */
        const float projected_distance = dot(selected.P - ctx.ray_P, ctx.ray_D);
        if (isfinite_safe(projected_distance)) {
          camera_distance = clamp(projected_distance, 0.0f, segment_length);
        }
      }
#  endif
      deep_anchor = atmosphere_deep_capture_segment(kg,
                                                    state,
                                                    segment_length,
                                                    extinction,
                                                    scatter_weight,
                                                    density_integral,
                                                    camera_distance);
    }
#endif
    atmosphere_volume_enqueue_visibility(kg,
                                         state,
                                         render_buffer,
                                         &selected.light_sample,
                                         selected.P,
                                         ctx.ray_time,
                                         scatter,
                                         selected.is_constant_light_shader,
                                         deep_anchor);
  }
#if __DEEP_BOUNDED_POLICY__ > 0
  else if (capture_deep) {
    atmosphere_deep_capture_segment(
        kg, state, segment_length, extinction, scatter_weight, density_integral);
  }
#endif
}

#undef ATMOSPHERE_VOLUME_SAMPLE_PDF_CUTOFF
#undef ATMOSPHERE_VOLUME_SHADOW_RAY_EPSILON
CCL_NAMESPACE_END
