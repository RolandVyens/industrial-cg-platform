/* SPDX-FileCopyrightText: 2026 Blender Authors
 *
 * SPDX-License-Identifier: Apache-2.0 */

#pragma once

/* Included after the platform adapters and DeepBoundedRecord. */
template<bool Physical>
__device__ __forceinline__ float deep_bounded_encoded_alpha(
    const DeepBoundedRecord<Physical> &record, const bool with_rgb)
{
  if constexpr (Physical) {
    /* Nuke's DeepToImage skips exactly zero-alpha samples. A tiny opacity
     * survives both FLOAT and HALF. K32 bounds the extra coverage to 2^-15. */
    constexpr float minimum = 0x1p-20f;
    if (with_rgb && record.alpha < minimum && deep_bounded_atmosphere_source(record) &&
        (record.rgb[0] != 0.0f || record.rgb[1] != 0.0f || record.rgb[2] != 0.0f))
    {
      return minimum;
    }
  }
  return record.alpha;
}
