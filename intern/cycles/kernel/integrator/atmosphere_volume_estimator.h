/* SPDX-FileCopyrightText: 2026 Blender Authors
 *
 * SPDX-License-Identifier: Apache-2.0 */

#pragma once
#include "kernel/closure/volume_util.h"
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
  float camera_visibility;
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
                                            const float3 scatter_color,
                                            const float camera_visibility)
{
  AtmosphereLightVolumeContext ctx;
  ctx.segment_length = segment_length;
  ctx.density = density;
  ctx.extinction = extinction;
  ctx.scatter_color = scatter_color;
  ctx.camera_visibility = camera_visibility;
  ctx.anisotropy = kernel_data.atmosphere_volume.anisotropy;
  ctx.ray_D = INTEGRATOR_STATE(state, ray, D);
  ctx.ray_P = INTEGRATOR_STATE(state, ray, P) + ctx.ray_D *
                                                   INTEGRATOR_STATE(state, ray, tmin);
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
    *camera_transmittance = exp(-atmosphere_volume_camera_optical_depth(
        kg, density_integral, distance));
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
  const float product_weight = safe_divide(ctx->camera_visibility * density, distance_pdf);
  node.scatter = scatter_color * source.pre_emission_radiance * camera_transmittance *
                 light_transmittance * (phase * product_weight);
  node.light_sample = source.light_sample;
  node.P = P;
  node.is_constant_light_shader = source.is_constant_light_shader;
  node.valid = true;
  return node;
}

ccl_device_noinline void atmosphere_volume_enqueue_delivery_scatter(KernelGlobals kg,
                                                                    IntegratorState state,
                                                                    ccl_global float *ccl_restrict
                                                                        render_buffer,
                                                                    const float segment_length,
                                                                    const float density,
                                                                    const float3 extinction,
                                                                    const float3 scatter_color,
                                                                    const float camera_visibility,
                                                                    const ccl_private
                                                                        AtmosphereCameraDensityIntegral
                                                                            *density_integral,
                                                                    const uint sample)
{
  const bool has_density_program = kernel_data.atmosphere_volume.density_program_shader !=
                                   SHADER_NONE;
  if (!(kernel_data.integrator.use_direct_light && (density > 0.0f || has_density_program) &&
        (reduce_max(extinction) > 0.0f || has_density_program) && segment_length > 0.0f &&
        camera_visibility > 0.0f))
  {
    return;
  }

  const int num_lights = kernel_data.integrator.num_lights;
  if (num_lights <= 0) {
    return;
  }

  const AtmosphereLightVolumeContext ctx = atmosphere_volume_make_light_volume_context(
      kg, state, segment_length, density, extinction, scatter_color, camera_visibility);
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
    AtmosphereLocalLightRecord record;
    if (!atmosphere_volume_build_local_light_record(kg,
                                                    lamp,
                                                    ctx.ray_P,
                                                    ctx.ray_D,
                                                    ctx.segment_length,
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
      if (!node.valid) {
        continue;
      }
      const float weight = reduce_max(fabs(node.scatter));
      if (!(weight > 0.0f) || !isfinite_safe(weight)) {
        continue;
      }
      weight_sum += weight;
      const float choose = uint_to_float_excl(hash_uint3(lamp_seed, node_index, 0x72f39d83u));
      if (choose * weight_sum < weight) {
        selected = node;
        selected_weight = weight;
      }
    }
  }

  if (selected_weight > 0.0f && isfinite_safe(weight_sum)) {
    const float3 scatter = (selected.scatter / selected_weight) * (weight_sum / node_count);
    atmosphere_volume_enqueue_visibility(kg,
                                         state,
                                         render_buffer,
                                         &selected.light_sample,
                                         selected.P,
                                         ctx.ray_time,
                                         scatter,
                                         selected.is_constant_light_shader);
  }
}

#undef ATMOSPHERE_VOLUME_SAMPLE_PDF_CUTOFF
#undef ATMOSPHERE_VOLUME_SHADOW_RAY_EPSILON
CCL_NAMESPACE_END
