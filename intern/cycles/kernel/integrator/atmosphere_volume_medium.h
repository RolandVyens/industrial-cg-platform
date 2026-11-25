/* SPDX-FileCopyrightText: 2026 Blender Authors
 *
 * SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include "kernel/closure/volume_util.h"
#include "kernel/types.h"

#include "util/math.h"

CCL_NAMESPACE_BEGIN

/* Pure uniform-medium math used by the Atmosphere Volume facade and estimator.
 * This Module deliberately knows nothing about lights, path state, or film output. */
ccl_device_inline float3 atmosphere_volume_medium_extinction(const float density,
                                                             const float attenuation,
                                                             const float3 attenuation_color)
{
  return make_float3(density) + attenuation * (one_float3() - attenuation_color);
}

ccl_device_inline float3 atmosphere_volume_medium_transmittance(const float3 extinction,
                                                                 const float distance)
{
  return exp(-extinction * distance);
}

ccl_device_inline float atmosphere_volume_medium_scalar_opacity(const float3 extinction,
                                                                 const float distance)
{
  return 1.0f - expf(-average(extinction) * distance);
}

ccl_device_inline float atmosphere_volume_phase_basic(const float cos_theta,
                                                       const float anisotropy)
{
  return phase_henyey_greenstein(cos_theta, clamp(anisotropy, -0.99f, 0.99f));
}

CCL_NAMESPACE_END
