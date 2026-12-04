/* SPDX-FileCopyrightText: 2026 Blender Authors
 *
 * SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include <cfloat>
#include <cmath>

#include "kernel/types.h"
#include "util/math.h"
#include "util/transform.h"
#include "util/vector.h"

CCL_NAMESPACE_BEGIN

static constexpr int ATMOSPHERE_BOUNDS_LEAF_SIZE = 8;

/* Bound the transformed spot cone around the same axis used by the disk proposal. */
inline float atmosphere_spot_disk_cone_cos(const float3 u,
                                           const float3 v,
                                           const float3 axis,
                                           const float local_cos)
{
  if (!(local_cos > 0.0f && local_cos < 1.0f)) {
    return 0.0f;
  }

  const auto dot_double = [](const float3 a, const float3 b) {
    return double(a.x) * b.x + double(a.y) * b.y + double(a.z) * b.z;
  };
  const double axis_length = std::sqrt(dot_double(axis, axis));
  if (!(axis_length > 0.0) || !std::isfinite(axis_length)) {
    return 0.0f;
  }

  const double cos_squared = double(local_cos) * local_cos;
  const double slope = std::sqrt((1.0 - cos_squared) / cos_squared);

  /* Shear can tilt the transverse columns toward the axis. Bound the smallest forward
   * projection and use the largest row sum of their Gram matrix to bound transverse length. */
  const double axial_min = axis_length -
                           slope * std::hypot(dot_double(axis, u), dot_double(axis, v)) /
                               axis_length;
  const double radial_sq_bound = std::fmax(dot_double(u, u), dot_double(v, v)) +
                                 std::abs(dot_double(u, v));
  if (!(axial_min > 0.0 && radial_sq_bound > 0.0) || !std::isfinite(radial_sq_bound)) {
    return 0.0f;
  }

  /* Round outward to leave room for float normalization on the device. */
  const double radial_max = slope * std::sqrt(radial_sq_bound);
  const float cosine = float(axial_min / std::hypot(axial_min, radial_max));
  return max(0.0f, cosine - 4.0f * FLT_EPSILON);
}

struct AtmosphereLightBounds {
  int axis = 0;
  float origin = 0.0f;
  float slope_lo[2] = {};
  float slope_hi[2] = {};
  float extent_lo[2] = {};
  float extent_hi[2] = {};
};

/* Project a light cone into two wedges about a signed principal axis. The wedges remain
 * unbounded so the same index is valid for every camera and integration length. */
inline AtmosphereLightBounds atmosphere_light_bounds(const KernelLight &light,
                                                     const Transform &tfm)
{
  /* The center-time wedges cannot reject a moving emitter. Keep its leaf
   * unbounded while retaining the existing pruning of static lights. */
  if (light.motion_descriptor & (LIGHT_MOTION_TRANSFORM | LIGHT_MOTION_SHAPE | LIGHT_MOTION_SUN)) {
    return {};
  }
  float3 apex = light.co;
  float3 center;
  float3 radial;
  if (light.type == LIGHT_SPOT) {
    if (light.spot.atmosphere_has_shear) {
      return {};
    }
    const float cosine_sq = sqr(light.spot.cos_half_spot_angle);
    if (!(cosine_sq >= 1e-4f && cosine_sq <= 1.0f)) {
      return {};
    }
    center = -transform_get_column(&tfm, 2);
    const float3 u = transform_get_column(&tfm, 0);
    const float3 v = transform_get_column(&tfm, 1);
    const float slope = sqrtf(max(0.0f, (1.0f - cosine_sq) / cosine_sq));
    radial = make_float3(len(make_float2(u.x, v.x)),
                         len(make_float2(u.y, v.y)),
                         len(make_float2(u.z, v.z))) *
             (slope * 1.0001f + 1e-6f);
    const float3 dir = light.spot.dir;
    apex -= dir * light.spot.ray_segment_dp;
  }
  else if (light.type == LIGHT_AREA) {
    const float slope = light.area.tan_half_spread;
    if (!(slope >= 1e-5f && slope < 1.0f)) {
      return {};
    }
    const float extent = 0.5f * (light.area.invarea < 0.0f ?
                                     max(light.area.len_u, light.area.len_v) :
                                     len(make_float2(light.area.len_u, light.area.len_v)));
    center = light.area.dir;
    radial = make_float3(slope * 1.0001f + 1e-6f);
    apex -= center * (extent / slope);
  }
  else {
    return {};
  }
  if (!isfinite_safe(apex.x) || !isfinite_safe(apex.y) || !isfinite_safe(apex.z)) {
    return {};
  }
  const float3 axial = fabs(center) - radial;
  int w = (axial.y > axial.x) ? 1 : 0;
  w = (axial.z > axial[w]) ? 2 : w;
  const float min_w = axial[w];
  const float max_w = fabsf(center[w]) + radial[w];
  if (!(min_w > 0.25f * max_w) || !isfinite_safe(max_w)) {
    return {};
  }
  AtmosphereLightBounds bounds;
  bounds.axis = center[w] > 0 ? w + 1 : -w - 1;
  bounds.origin = center[w] > 0 ? apex[w] : -apex[w];
  for (int i = 0; i < 2; i++) {
    const int u = (w + 1 + i) % 3;
    const float lo = center[u] - radial[u];
    const float hi = center[u] + radial[u];
    bounds.slope_lo[i] = lo / (lo < 0.0f ? min_w : max_w);
    bounds.slope_hi[i] = hi / (hi > 0.0f ? min_w : max_w);
    if (!isfinite_safe(bounds.slope_lo[i]) || !isfinite_safe(bounds.slope_hi[i])) {
      return {};
    }
    bounds.extent_lo[i] = bounds.extent_hi[i] = apex[u];
  }
  return bounds;
}

inline AtmosphereLightBounds atmosphere_light_bounds_union(const AtmosphereLightBounds &a,
                                                           const AtmosphereLightBounds &b)
{
  if (a.axis == 0 || a.axis != b.axis) {
    return {};
  }
  AtmosphereLightBounds bounds;
  bounds.axis = a.axis;
  bounds.origin = min(a.origin, b.origin);
  for (int i = 0; i < 2; i++) {
    const float lo = min(a.slope_lo[i], b.slope_lo[i]);
    const float hi = max(a.slope_hi[i], b.slope_hi[i]);
    bounds.slope_lo[i] = lo;
    bounds.slope_hi[i] = hi;
    bounds.extent_lo[i] = min(a.extent_lo[i] - lo * (a.origin - bounds.origin),
                              b.extent_lo[i] - lo * (b.origin - bounds.origin));
    bounds.extent_hi[i] = max(a.extent_hi[i] - hi * (a.origin - bounds.origin),
                              b.extent_hi[i] - hi * (b.origin - bounds.origin));
  }
  return bounds;
}

inline AtmosphereLightBounds atmosphere_build_light_bounds(
    vector<float> &nodes,
    const vector<AtmosphereLightBounds> &leaf,
    const int first,
    const int end,
    int &prunable_lights)
{
  const size_t base = nodes.size();
  nodes.resize(base + ATMOSPHERE_BOUND_STRIDE, 0.0f);
  AtmosphereLightBounds bounds = leaf[first];
  if (end - first <= ATMOSPHERE_BOUNDS_LEAF_SIZE) {
    for (int lamp = first + 1; lamp < end; lamp++) {
      bounds = atmosphere_light_bounds_union(bounds, leaf[lamp]);
    }
    if (bounds.axis != 0) {
      prunable_lights += end - first;
    }
    nodes[base + ATMOSPHERE_BOUND_FIRST_LAMP] = float(first);
    nodes[base + ATMOSPHERE_BOUND_LAMP_COUNT] = float(end - first);
  }
  else {
    const int middle = first + (end - first) / 2;
    const AtmosphereLightBounds left = atmosphere_build_light_bounds(
        nodes, leaf, first, middle, prunable_lights);
    const AtmosphereLightBounds right = atmosphere_build_light_bounds(
        nodes, leaf, middle, end, prunable_lights);
    bounds = atmosphere_light_bounds_union(left, right);
  }
  nodes[base + ATMOSPHERE_BOUND_END] = float(nodes.size() / ATMOSPHERE_BOUND_STRIDE);
  nodes[base + ATMOSPHERE_BOUND_AXIS] = float(bounds.axis);
  nodes[base + ATMOSPHERE_BOUND_ORIGIN] = bounds.origin;
  for (int i = 0; i < 2; i++) {
    nodes[base + ATMOSPHERE_BOUND_SLOPE_LO + i] = bounds.slope_lo[i];
    nodes[base + ATMOSPHERE_BOUND_SLOPE_HI + i] = bounds.slope_hi[i];
    nodes[base + ATMOSPHERE_BOUND_EXTENT_LO + i] = bounds.extent_lo[i];
    nodes[base + ATMOSPHERE_BOUND_EXTENT_HI + i] = bounds.extent_hi[i];
  }
  return bounds;
}

CCL_NAMESPACE_END
