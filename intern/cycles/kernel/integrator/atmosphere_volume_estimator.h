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
  ctx.ray_P = INTEGRATOR_STATE(state, ray, P) + ctx.ray_D *
                                                   INTEGRATOR_STATE(state, ray, tmin);
  ctx.ray_time = INTEGRATOR_STATE(state, ray, time);
  ctx.path_flag = INTEGRATOR_STATE(state, path, flag);
  ctx.object_receiver = kernel_data.background.object_index;
  ctx.shader_flags = SD_BSDF_HAS_TRANSMISSION;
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
    const int lamp,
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
  if (!light_sample<false, true>(kg,
                                 lamp,
                                 atmosphere_volume_light_surface_sample(node_index, rotation),
                                 P,
                                 zero_float3(),
                                 ctx->ray_time,
                                 ctx->shader_flags,
                                 ctx->path_flag,
                                 &ls) ||
      ls.type != LIGHT_SUN || !(ls.pdf > 0.0f) || !isfinite_safe(ls.pdf) || ls.eval_fac <= 0.0f)
  {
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
                                                      const float native_fraction)
{
  DeepCaptureRecord record = {};
  record.z = deep_bounded_ray_depth(kg, ray.P, ray.D, ray.tmin + a);
  record.z_back = deep_bounded_ray_depth(kg, ray.P, ray.D, ray.tmin + b);
  record.alpha = deep_bounded_surface_alpha(kg, state, transmission, 0.0f);
  record.object = native ? native->object : DEEP_BOUNDED_NONSURFACE;
  if (native) {
    record.shader = native->shader;
#  if __DEEP_BOUNDED_POLICY__ == 3
    for (int c = 0; c < 3; ++c) {
      record.rgb[c] = native_fraction * native->rgb[c];
    }
#  endif
  }
  (void)native_fraction;
  if (record.alpha == 0.0f && !native) {
    return true;
  }
  return deep_bounded_append(kg, state, DeepBoundedSourceKind::VOLUME, record, record.z_back, false);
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
  const bool overlaps_native =
      (kernel_data.kernel_features & KERNEL_FEATURE_VOLUME) &&
      deep_bounded_take_atmosphere_overlap(
          kg,
          state,
          deep_bounded_ray_depth(kg, ray.P, ray.D, ray.tmin),
          deep_bounded_ray_depth(kg, ray.P, ray.D, ray.tmin + segment_length),
          native,
          native_transmission);
  const float native_depth = !overlaps_native ? 0.0f :
                             native_transmission > 0.0f ? -logf(native_transmission) :
                                                         FLT_MAX;
  const float native_opacity = 1.0f - native_transmission;

  const bool has_point = __DEEP_BOUNDED_POLICY__ == 3 && scatter_distance > 0.0f &&
                         scatter_distance < segment_length;
  constexpr int max_refinement = 4;
  constexpr float absolute_error = 1e-3f;
  float anchor = 0.0f;
  float a = 0.0f;
  float3 tau_a = zero_float3();
  float prefix_a = 1.0f;
  for (int step = 0; step < (density ? ATMOSPHERE_VOLUME_FIELD_STEPS : 1); ++step) {
    const float base_end =
        density && step + 1 < ATMOSPHERE_VOLUME_FIELD_STEPS ?
            min(float(step + 1) * density->step_size, segment_length) : segment_length;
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
      if (error_bound > absolute_error && remaining < max_refinement &&
          middle > a && middle < b)
      {
        deferred[remaining++] = b;
        b = middle;
        continue;
      }
      const float prefix_b = atmosphere_deep_prefix(medium, tau_b);
      const float conditional = prefix_a > 0.0f ?
                                    deep_bounded_unit(prefix_b / prefix_a) : 1.0f;
      const float native_part = (b - a) / segment_length;
      const float native_interval_depth = native_depth * native_part;
      const float native_fraction = native_opacity > 0.0f ?
          expf(-native_depth * (a / segment_length)) * -expm1f(-native_interval_depth) /
              native_opacity :
          native_part;
      if (!atmosphere_deep_append_interval(kg,
                                            state,
                                            ray,
                                            a,
                                            b,
                                            conditional * expf(-native_interval_depth),
                                            overlaps_native ? &native : nullptr,
                                            native_fraction))
      {
        return 0.0f;
      }
      if (has_point && b == scatter_distance) {
        DeepCaptureRecord point = {};
        point.z = point.z_back = deep_bounded_ray_depth(kg, ray.P, ray.D, ray.tmin + b);
        point.object = DEEP_BOUNDED_NONSURFACE | DEEP_BOUNDED_ELIGIBLE;
        point.shader = DEEP_BOUNDED_ATMOSPHERE_SHADER;
        if (!deep_bounded_append(kg, state, DeepBoundedSourceKind::POINT, point, point.z, false)) {
          return 0.0f;
        }
        anchor = point.z;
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

ccl_device_noinline void atmosphere_volume_enqueue_delivery_scatter(KernelGlobals kg,
                                                                    IntegratorState state,
                                                                    ccl_global float *ccl_restrict
                                                                        render_buffer,
                                                                    const float segment_length,
                                                                    const float density,
                                                                    const float3 extinction,
                                                                    const float3 scatter_color,
                                                                    const float3 scatter_weight,
                                                                    const ccl_private
                                                                        AtmosphereCameraDensityIntegral
                                                                            *density_integral,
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
    const bool is_sun = light->type == LIGHT_SUN;
    AtmosphereLocalLightRecord record;
    if (is_sun) {
      if ((light->shader_id & SHADER_EXCLUDE_SCATTER) ||
          ((ctx.path_flag & PATH_RAY_SHADOW_CATCHER_PASS) &&
           (light->shader_id & SHADER_EXCLUDE_SHADOW_CATCHER)) ||
          !light_link_object_match(kg, ctx.object_receiver, light->object_id))
      {
        continue;
      }
    }
    else if (!atmosphere_volume_build_local_light_record(kg,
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
    AtmosphereEquiangularDistribution distribution = {};
    if (!is_sun) {
      distribution = atmosphere_volume_equiangular_distribution(ctx.ray_P, ctx.ray_D, record);
    }
    const float2 rotation = atmosphere_volume_light_surface_rotation(
        lamp, ctx.pixel_index, sample, (uint)kernel_data.integrator.seed);
    const AtmosphereLampEmission emission = atmosphere_volume_lamp_emission(kg, lamp);
    AtmosphereSunDistanceDistribution sun_distribution = {};
    bool fold_sun = false;
    if (is_sun) {
      const float reference_density =
          density_integral ?
              density_integral->density_prefix[ATMOSPHERE_VOLUME_FIELD_STEPS] / segment_length :
              density;
      const float3 reference_extinction = atmosphere_volume_optical_depth_from_density(
          kg, reference_density, 1.0f);
      sun_distribution = atmosphere_volume_sun_distance_distribution(
          segment_length, reduce_min(reference_extinction), density_integral != nullptr);
      fold_sun = density_integral == nullptr &&
                 kernel_data.atmosphere_volume.color_program_shader == SHADER_NONE &&
                 extinction.x == extinction.y && extinction.y == extinction.z &&
                 emission.is_constant && !light_has_motion(light) &&
                 light->sun.one_minus_cosangle == 0.0f;
    }
    const uint lamp_seed = hash_uint3(
        (uint)kernel_data.integrator.seed, ctx.pixel_index, (uint)lamp);
    const int candidate_count = fold_sun ? 1 : node_count;
    for (int stratum = 0; stratum < candidate_count; stratum++) {
      const uint node_index = sample * node_count + stratum;
      const float jitter = uint_to_float_excl(hash_uint2(lamp_seed, node_index));
      const float xi = fold_sun ? jitter : (stratum + jitter) * (1.0f / node_count);
      AtmosphereProductDomainNode node;
      if (is_sun) {
        node = atmosphere_volume_eval_sun_node(kg,
                                               state,
                                               &ctx,
                                               density_integral,
                                               sun_distribution,
                                               lamp,
                                               emission,
                                               rotation,
                                               xi,
                                               (int)node_index);
        if (fold_sun) {
          node.scatter *= float(node_count);
        }
      }
      else {
        node = atmosphere_volume_eval_product_domain_node(kg,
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
      }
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
    /* This segment's camera mixture is shared by every candidate. Apply it after selection. */
    const float3 scatter = (selected.scatter / selected_weight) *
                           (weight_sum / node_count) * scatter_weight;
    float deep_anchor = 0.0f;
#if __DEEP_BOUNDED_POLICY__ > 0
    if (capture_deep) {
      float camera_distance = -1.0f;
#  if __DEEP_BOUNDED_POLICY__ == 3
      camera_distance = selected.camera_distance;
#  endif
      deep_anchor = atmosphere_deep_capture_segment(
          kg, state, segment_length, extinction, scatter_weight, density_integral, camera_distance);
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
