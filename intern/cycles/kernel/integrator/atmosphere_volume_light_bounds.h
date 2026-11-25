/* SPDX-FileCopyrightText: 2026 Blender Authors
 *
 * SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include "kernel/types.h"

CCL_NAMESPACE_BEGIN

struct AtmosphereLightIterator {
  int table = 0;
  int next_node = 0;
  int end_node = 0;
  int next_lamp = 0;
  int end_lamp = 0;
  int lamp_remap = -1;
};

ccl_device_inline float atmosphere_light_bound_field(KernelGlobals kg,
                                                     const int base,
                                                     const int field)
{
  return kernel_data_fetch(lookup_table, base + field);
}

ccl_device_inline bool atmosphere_light_clip_bound(const float start,
                                                   const float end,
                                                   ccl_private Interval<float> *range)
{
  if (start < 0.0f) {
    if (end < 0.0f) {
      return false;
    }
    range->min = max(range->min, start / (start - end));
  }
  else if (end < 0.0f) {
    range->max = min(range->max, start / (start - end));
  }
  return range->min <= range->max + 2e-5f;
}

ccl_device_inline bool atmosphere_light_bound_intersects(KernelGlobals kg,
                                                         const int base,
                                                         const float3 start,
                                                         const float3 end)
{
  /* An unbounded member or an incompatible orientation group has no common bound. */
  const int axis = (int)atmosphere_light_bound_field(kg, base, ATMOSPHERE_BOUND_AXIS);
  if (axis == 0) {
    return true;
  }
  const int w = abs(axis) - 1;
  const float3 s = w == 2 ? start :
                   w == 0 ? make_float3(start.y, start.z, start.x) :
                            make_float3(start.z, start.x, start.y);
  const float3 e = w == 2 ? end :
                   w == 0 ? make_float3(end.y, end.z, end.x) :
                            make_float3(end.z, end.x, end.y);
  const float sign = axis > 0 ? 1.0f : -1.0f;
  const float origin = atmosphere_light_bound_field(kg, base, ATMOSPHERE_BOUND_ORIGIN);
  const float ws = sign * s.z - origin;
  const float we = sign * e.z - origin;
  /* World-space padding covers offset and endpoint roundoff. The exact lamp test
   * still determines the integration interval. */
  const float margin = 1e-3f + 2e-5f * max(fabsf(origin), max(fabsf(s.z), fabsf(e.z)));
  Interval<float> range = {0.0f, 1.0f};
  if (!atmosphere_light_clip_bound(ws + margin, we + margin, &range)) {
    return false;
  }
  for (int i = 0; i < 2; i++) {
    const float a = i == 0 ? s.x : s.y;
    const float b = i == 0 ? e.x : e.y;
    const float guard = max(margin, 1e-3f + 2e-5f * max(fabsf(a), fabsf(b)));
    const float l = atmosphere_light_bound_field(kg, base, ATMOSPHERE_BOUND_SLOPE_LO + i);
    const float h = atmosphere_light_bound_field(kg, base, ATMOSPHERE_BOUND_SLOPE_HI + i);
    const float lo = atmosphere_light_bound_field(kg, base, ATMOSPHERE_BOUND_EXTENT_LO + i);
    const float hi = atmosphere_light_bound_field(kg, base, ATMOSPHERE_BOUND_EXTENT_HI + i);
    if (!atmosphere_light_clip_bound(a - l * ws - lo + guard, b - l * we - lo + guard, &range) ||
        !atmosphere_light_clip_bound(hi + guard - a + h * ws, hi + guard - b + h * we, &range))
    {
      return false;
    }
  }
  return true;
}

ccl_device_inline AtmosphereLightIterator atmosphere_light_iterator(KernelGlobals kg,
                                                                    const int num_lights)
{
  AtmosphereLightIterator iterator;
  if (num_lights >= 32) {
    iterator.table = kernel_data_fetch(lights, 0).atmosphere_bounds_offset;
  }
  if (iterator.table != 0) {
    const bool remapped = iterator.table < 0;
    iterator.table = abs(iterator.table) - 1;
    iterator.end_node = (int)atmosphere_light_bound_field(
        kg, iterator.table, ATMOSPHERE_BOUND_END);
    if (remapped) {
      iterator.lamp_remap = iterator.table + iterator.end_node * ATMOSPHERE_BOUND_STRIDE;
    }
  }
  else {
    iterator.end_lamp = num_lights;
  }
  return iterator;
}

ccl_device_inline int atmosphere_light_next(KernelGlobals kg,
                                            ccl_private AtmosphereLightIterator *iterator,
                                            const float3 start,
                                            const float3 end)
{
  while (iterator->next_lamp == iterator->end_lamp) {
    if (iterator->next_node == iterator->end_node) {
      return -1;
    }
    const int base = iterator->table + iterator->next_node * ATMOSPHERE_BOUND_STRIDE;
    if (!atmosphere_light_bound_intersects(kg, base, start, end)) {
      iterator->next_node = (int)atmosphere_light_bound_field(kg, base, ATMOSPHERE_BOUND_END);
      continue;
    }
    iterator->next_node++;
    const int count = (int)atmosphere_light_bound_field(kg, base, ATMOSPHERE_BOUND_LAMP_COUNT);
    if (count > 0) {
      iterator->next_lamp = (int)atmosphere_light_bound_field(
          kg, base, ATMOSPHERE_BOUND_FIRST_LAMP);
      iterator->end_lamp = iterator->next_lamp + count;
    }
  }
  const int lamp = iterator->next_lamp++;
  return iterator->lamp_remap >= 0 ?
             int(kernel_data_fetch(lookup_table, iterator->lamp_remap + lamp)) :
             lamp;
}

CCL_NAMESPACE_END
