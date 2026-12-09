/* SPDX-FileCopyrightText: 2026 Blender Authors
 *
 * SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include "kernel/types.h"

CCL_NAMESPACE_BEGIN

/* Conservative upper bound used by the GPU scheduler before dispatching a main-path kernel.
 * Surface shading can branch one ordinary direct-light shadow, one AO shadow, and one independent
 * camera-visible Atmosphere shadow. MNEE reuses its pending shadow state in surface shading, so the
 * conservative surface bound remains valid. */
inline int integrator_max_shadow_paths_per_main_path(const DeviceKernel kernel,
                                                     const bool use_ao,
                                                     const bool use_atmosphere)
{
  switch (kernel) {
    case DEVICE_KERNEL_INTEGRATOR_SHADE_SURFACE:
    case DEVICE_KERNEL_INTEGRATOR_SHADE_SURFACE_RAYTRACE:
      return 1 + int(use_ao) + int(use_atmosphere);

    case DEVICE_KERNEL_INTEGRATOR_SHADE_BACKGROUND:
    case DEVICE_KERNEL_INTEGRATOR_SHADE_LIGHT_FORWARD:
      return int(use_atmosphere);

    case DEVICE_KERNEL_INTEGRATOR_SHADE_VOLUME:
    case DEVICE_KERNEL_INTEGRATOR_SHADE_VOLUME_RAY_MARCHING:
      return 1 + int(use_atmosphere);

    case DEVICE_KERNEL_INTEGRATOR_INTERSECT_MNEE:
    case DEVICE_KERNEL_INTEGRATOR_SHADE_DEDICATED_LIGHT:
      return 1;

    default:
      return 0;
  }
}

CCL_NAMESPACE_END
