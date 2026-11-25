/* SPDX-FileCopyrightText: 2026 Blender Authors
 *
 * SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include "kernel/film/light_passes.h"
#include "kernel/util/colorspace.h"

#include "util/math.h"

CCL_NAMESPACE_BEGIN

ccl_device_inline void film_write_atmosphere_accumulator_count_value(
    ccl_global float *ccl_restrict completed_items)
{
  film_write_pass_float(completed_items, 1.0f);
}

ccl_device_inline void film_write_atmosphere_accumulator_count(
    KernelGlobals kg,
    ConstIntegratorState state,
    ccl_global float *ccl_restrict render_buffer)
{
#ifdef __PASSES__
  if (kernel_data.film.pass_atmosphere_sample_count == PASS_UNUSED) {
    return;
  }

  ccl_global float *buffer = film_pass_pixel_render_buffer(kg, state, render_buffer);
  film_write_atmosphere_accumulator_count_value(
      buffer + kernel_data.film.pass_atmosphere_sample_count);
#else
  (void)kg;
  (void)state;
  (void)render_buffer;
#endif
}

ccl_device_inline void film_write_atmosphere_camera_contribution(
    KernelGlobals kg,
    ConstIntegratorState state,
    const float alpha,
    ccl_global float *ccl_restrict render_buffer)
{
#ifdef __PASSES__
  if (kernel_data.film.pass_atmosphere == PASS_UNUSED ||
      kernel_data.film.pass_atmosphere_sample_count == PASS_UNUSED)
  {
    return;
  }

  ccl_global float *buffer = film_pass_pixel_render_buffer(kg, state, render_buffer);
  const Spectrum throughput = INTEGRATOR_STATE(state, path, throughput);
  /* The camera initializer owns the sample count. */
  film_write_pass_float(buffer + kernel_data.film.pass_atmosphere + 3,
                        average(throughput) * alpha);
#else
  (void)kg;
  (void)state;
  (void)alpha;
  (void)render_buffer;
#endif
}

/* The camera's resolved scatter is part of Combined before any display, denoising, or adaptive
 * sampling pass reads it. Keep the same contribution in the standalone Atmosphere pass. */
ccl_device_inline void film_write_atmosphere_radiance(
    KernelGlobals kg,
    ccl_global float *ccl_restrict buffer,
    const Spectrum contribution,
    const int sample,
    const int lightgroup)
{
  if (kernel_data.film.pass_atmosphere != PASS_UNUSED) {
    film_write_pass_spectrum(buffer + kernel_data.film.pass_atmosphere, contribution);
  }
  film_write_pass_spectrum(buffer + kernel_data.film.pass_combined, contribution);
  film_write_adaptive_buffer(kg, sample, contribution, buffer);
  film_write_lightgroup_pass(buffer, kernel_data.film.pass_lightgroup, lightgroup, contribution);
}

ccl_device_inline void film_write_atmosphere_accumulator_scatter(
    KernelGlobals kg,
    ConstIntegratorState state,
    const float3 scatter_rgb,
    const int lightgroup,
    ccl_global float *ccl_restrict render_buffer)
{
#ifdef __PASSES__
  if (is_zero(scatter_rgb)) {
    return;
  }

  ccl_global float *buffer = film_pass_pixel_render_buffer(kg, state, render_buffer);
  Spectrum contribution = INTEGRATOR_STATE(state, path, throughput) *
                          rgb_to_spectrum(scatter_rgb);
  film_clamp_light(kg, &contribution, 0);
  film_write_atmosphere_radiance(
      kg, buffer, contribution, INTEGRATOR_STATE(state, path, sample), lightgroup);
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
 * throughput. Camera initialization and segment shading own the count and alpha respectively. */
ccl_device_inline void film_write_atmosphere_shadow_scatter(
    KernelGlobals kg,
    ConstIntegratorShadowState state,
    ccl_global float *ccl_restrict render_buffer)
{
#ifdef __PASSES__
  ccl_global float *buffer = film_pass_pixel_render_buffer_shadow(kg, state, render_buffer);
  Spectrum contribution = INTEGRATOR_STATE(state, shadow_path, throughput);
  film_clamp_light(kg, &contribution, 0);
  film_write_atmosphere_radiance(kg,
                                buffer,
                                contribution,
                                INTEGRATOR_STATE(state, shadow_path, sample),
                                int(INTEGRATOR_STATE(state, shadow_path, lightgroup)) - 1);
#else
  (void)kg;
  (void)state;
  (void)render_buffer;
#endif
}

CCL_NAMESPACE_END
