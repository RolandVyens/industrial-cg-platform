/* SPDX-FileCopyrightText: 2026 Blender Authors
 *
 * SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include "kernel/film/light_passes.h"
#include "kernel/util/colorspace.h"

#include "util/math.h"

CCL_NAMESPACE_BEGIN

ccl_device_inline void film_write_atmosphere_camera_contribution(
    KernelGlobals kg,
    ConstIntegratorState state,
    const float alpha,
    ccl_global float *ccl_restrict render_buffer)
{
#ifdef __PASSES__
  if (kernel_data.film.pass_atmosphere == PASS_UNUSED) {
    return;
  }

  ccl_global float *buffer = film_pass_pixel_render_buffer(kg, state, render_buffer);
  /* The standalone pass is normalized by Film's regular camera sample count. */
  film_write_pass_float(buffer + kernel_data.film.pass_atmosphere + 3, alpha);
#else
  (void)kg;
  (void)state;
  (void)alpha;
  (void)render_buffer;
#endif
}

/* Route radiance like the native Film passes so the matched catcher path and matte
 * are included in the shadow ratio. Only the original path owns the Atmosphere AOV. */
ccl_device_inline void film_write_atmosphere_radiance(
    KernelGlobals kg,
    ccl_global float *ccl_restrict buffer,
    const Spectrum contribution,
    const uint32_t path_flag,
    const int sample,
    const int lightgroup)
{
  if (!(path_flag & PATH_RAY_SHADOW_CATCHER_PASS) &&
      kernel_data.film.pass_atmosphere != PASS_UNUSED)
  {
    film_write_pass_spectrum(buffer + kernel_data.film.pass_atmosphere, contribution);
  }
#ifdef __SHADOW_CATCHER__
  if (film_write_shadow_catcher(kg, path_flag, contribution, buffer)) {
    return;
  }
#endif
  if (kernel_data.film.pass_combined != PASS_UNUSED) {
    film_write_pass_spectrum(buffer + kernel_data.film.pass_combined, contribution);
  }
  film_write_adaptive_buffer(kg, sample, contribution, buffer);
  if (!(path_flag & PATH_RAY_SHADOW_CATCHER_HIT)) {
    film_write_lightgroup_pass(buffer, kernel_data.film.pass_lightgroup, lightgroup, contribution);
    /* Atmosphere is direct single scattering from the selected light. */
    film_write_lightgroup_split_pass(
        kg, buffer, kernel_data.film.pass_lightgroup_volume, lightgroup, contribution);
    film_write_lightgroup_split_pass(
        kg, buffer, kernel_data.film.pass_lightgroup_volume_direct, lightgroup, contribution);
  }
}

ccl_device_inline void film_write_atmosphere_accumulator_scatter(
    KernelGlobals kg,
    ConstIntegratorState state,
    const float3 scatter_rgb,
    const int lightgroup,
    ccl_global float *ccl_restrict render_buffer,
    const float deep_anchor)
{
#if __DEEP_BOUNDED_POLICY__ != 3
  (void)deep_anchor;
#endif
#ifdef __PASSES__
  if (is_zero(scatter_rgb)) {
    return;
  }

  ccl_global float *buffer = film_pass_pixel_render_buffer(kg, state, render_buffer);
  Spectrum contribution = INTEGRATOR_STATE(state, path, throughput) *
                          rgb_to_spectrum(scatter_rgb);
  film_clamp_light(kg, &contribution, 0);
#  if __DEEP_BOUNDED_POLICY__ == 3
  if (deep_anchor > 0.0f && deep_bounded_active(kg)) {
    deep_bounded_write_atmosphere_rgb(
        kg, INTEGRATOR_STATE(state, path, deep_bounded_slot_kind), deep_anchor, contribution);
  }
#  endif
  film_write_atmosphere_radiance(kg,
                                buffer,
                                contribution,
                                INTEGRATOR_STATE(state, path, flag),
                                INTEGRATOR_STATE(state, path, sample),
                                lightgroup);
#else
  (void)kg;
  (void)state;
  (void)scatter_rgb;
  (void)lightgroup;
  (void)render_buffer;
#endif
}

ccl_device_inline bool film_is_atmosphere_shadow(ConstIntegratorShadowState state)
{
  return (INTEGRATOR_STATE(state, shadow_path, flag) & PATH_RAY_ATMOSPHERE) != 0;
}

/* The queued Cycles shadow path already contains the evaluated product and any transparent-shadow
 * throughput. Camera segment shading accumulates the standalone pass alpha. */
ccl_device_inline void film_write_atmosphere_shadow_scatter(
    KernelGlobals kg,
    ConstIntegratorShadowState state,
    ccl_global float *ccl_restrict render_buffer)
{
#ifdef __PASSES__
  ccl_global float *buffer = film_pass_pixel_render_buffer_shadow(kg, state, render_buffer);
  Spectrum contribution = INTEGRATOR_STATE(state, shadow_path, throughput);
  film_clamp_light(kg, &contribution, 0);
#  if __DEEP_BOUNDED_POLICY__ == 3
  if (deep_bounded_active(kg)) {
    deep_bounded_write_atmosphere_rgb(kg,
                                      INTEGRATOR_STATE(state, shadow_path, deep_bounded_slot_kind),
                                      INTEGRATOR_STATE(state, shadow_path, deep_bounded_anchor_z),
                                      contribution);
  }
#  endif
  film_write_atmosphere_radiance(kg,
                                buffer,
                                contribution,
                                INTEGRATOR_STATE(state, shadow_path, flag),
                                INTEGRATOR_STATE(state, shadow_path, sample),
                                int(INTEGRATOR_STATE(state, shadow_path, lightgroup)) - 1);
#else
  (void)kg;
  (void)state;
  (void)render_buffer;
#endif
}

CCL_NAMESPACE_END
