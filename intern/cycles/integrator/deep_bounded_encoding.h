/* SPDX-FileCopyrightText: 2026 Blender Authors
 *
 * SPDX-License-Identifier: Apache-2.0 */

#pragma once

/* Compensate earlier HALF alpha rounding at the existing streaming encoder.
 * Prefixes are coverage, not local alpha. Keep FLOAT and the model untouched. */
__device__ __forceinline__ float deep_bounded_half_alpha(const float alpha,
                                                        float &model_prefix,
                                                        const float encoded_prefix,
                                                        const float minimum)
{
  model_prefix = fmaf(1.0f - model_prefix, alpha, model_prefix);
  const float remaining = fmaxf(1.0f - encoded_prefix, 0x1p-23f);
  return fminf(1.0f, fmaxf(minimum, (model_prefix - encoded_prefix) / remaining));
}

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

template<bool Physical>
__device__ __forceinline__ float deep_bounded_alpha_for_encoding(
    const DeepBoundedRecord<Physical> &record,
    const bool with_rgb,
    const bool half,
    float &model_prefix,
    const float encoded_prefix)
{
  const float alpha = deep_bounded_encoded_alpha(record, with_rgb);
  if (!half) {
    return alpha;
  }
  float minimum = alpha != record.alpha ? alpha : 0.0f;
  if constexpr (Physical) {
    /* Compensation must not turn a representable radiance carrier into a
     * zero-alpha sample that DeepToImage discards. */
    if (with_rgb && alpha > 0x1p-25f &&
        (record.rgb[0] != 0.0f || record.rgb[1] != 0.0f || record.rgb[2] != 0.0f))
    {
      minimum = fmaxf(minimum, 0x1p-24f);
    }
  }
  return deep_bounded_half_alpha(alpha, model_prefix, encoded_prefix, minimum);
}
