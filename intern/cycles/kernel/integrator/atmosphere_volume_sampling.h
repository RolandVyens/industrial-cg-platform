/* SPDX-FileCopyrightText: 2026 Blender Authors
 *
 * SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include "util/math.h"

CCL_NAMESPACE_BEGIN

ccl_device_inline float atmosphere_volume_radical_inverse(int value, const int base)
{
  float result = 0.0f;
  const float inv_base = 1.0f / (float)base;
  float fraction = inv_base;

  while (value > 0) {
    const int digit = value % base;
    result += (float)digit * fraction;
    value /= base;
    fraction *= inv_base;
  }

  return min(result, 0.99999994f);
}

CCL_NAMESPACE_END
