/* SPDX-FileCopyrightText: 2026 Blender Authors
 * SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include "kernel/types.h"
#include "util/transform.h"

CCL_NAMESPACE_BEGIN

ccl_device_inline float3 light_transform_column(const ccl_private Transform *tfm, const int column)
{
  if (column == 0)
    return make_float3(tfm->x.x, tfm->y.x, tfm->z.x);
  if (column == 1)
    return make_float3(tfm->x.y, tfm->y.y, tfm->z.y);
  return make_float3(tfm->x.z, tfm->y.z, tfm->z.z);
}

/* Identical geometry/power conventions for Host packing and ray-time parameters. */
ccl_device_inline KernelSpotLight light_point_parameters(const float radius,
                                                         const bool normalize_power,
                                                         const bool sphere)
{
  KernelSpotLight p = {};
  p.radius = radius;
  const float area = 4.0f * M_PI_F * sqr(radius);
  p.eval_fac = (normalize_power ? 1.0f / (area == 0.0f ? 4.0f : area) : 1.0f) * M_1_PI_F;
  p.is_sphere = sphere && radius != 0.0f;
  return p;
}

ccl_device_inline void light_spot_geometry(ccl_private KernelSpotLight *p,
                                           const ccl_private Transform *tfm)
{
  const float3 direction = -light_transform_column(tfm, 2);
  const float w2 = len_squared(direction);
  const float u2 = len_squared(light_transform_column(tfm, 0));
  const float v2 = len_squared(light_transform_column(tfm, 1));
  p->dir = safe_normalize(direction);
  const float tangent = p->half_cot_half_spot_angle != 0.0f ? 0.5f / p->half_cot_half_spot_angle :
                                                              0.0f;
  const float t2 = sqr(tangent);
  p->cos_half_larger_spread = w2 > 0.0f ? inversesqrtf(1.0f + t2 * fmaxf(u2, v2) / w2) : 1.0f;
  /* A zero transverse axis cannot provide a finite clipping cone. The segment
   * consumer recognizes FLT_MAX as no cone clipping, not additional emission. */
  const float denominator = t2 * fminf(u2, v2);
  p->ray_segment_dp = denominator > 0.0f ?
                          (p->radius == 0.0f ? 0.0f : p->radius * sqrtf(1.0f + w2 / denominator)) :
                          FLT_MAX;
}

/* Same enclosing-cone construction as the Host Atmosphere adapter, evaluated
 * only by its dynamic-light consumers. Invalid/ill-conditioned bounds disable
 * this proposal optimization rather than truncate emitter support. */
ccl_device_inline void light_spot_atmosphere_geometry(ccl_private KernelSpotLight *p,
                                                      const ccl_private Transform *tfm)
{
  const float3 u = light_transform_column(tfm, 0), v = light_transform_column(tfm, 1);
  const float3 axis = -light_transform_column(tfm, 2);
  const float3 un = safe_normalize(u), vn = safe_normalize(v), wn = safe_normalize(axis);
  p->atmosphere_has_shear = p->radius > 0.0f &&
                            (fabsf(dot(un, vn)) > 1e-5f || fabsf(dot(un, wn)) > 1e-5f ||
                             fabsf(dot(vn, wn)) > 1e-5f);
  p->atmosphere_disk_cone_cos = 0.0f;
  const float c = p->cos_half_spot_angle, w = len(axis);
  if (p->is_sphere || !(p->radius > 0.0f && c > 0.0f && c < 1.0f && w > 0.0f))
    return;
  const float slope = sqrtf((1.0f - c * c) / (c * c));
  const float axial = w - slope * len(make_float2(dot(axis, u), dot(axis, v))) / w;
  const float radial_sq = fmaxf(len_squared(u), len_squared(v)) + fabsf(dot(u, v));
  const float denominator = sqrtf(axial * axial + slope * slope * radial_sq);
  if (axial > 0.0f && radial_sq > 0.0f && denominator > 0.0f && isfinite_safe(denominator)) {
    p->atmosphere_disk_cone_cos = fmaxf(0.0f, axial / denominator - 8.0f * FLT_EPSILON);
  }
}

ccl_device_inline KernelAreaLight light_area_geometry(const ccl_private Transform *tfm,
                                                      const float2 size,
                                                      const bool ellipse,
                                                      const bool normalize_power)
{
  KernelAreaLight p = {};
  p.axis_u = safe_normalize_len(light_transform_column(tfm, 0) * size.x, &p.len_u);
  p.axis_v = safe_normalize_len(light_transform_column(tfm, 1) * size.y, &p.len_v);
  p.dir = safe_normalize(-light_transform_column(tfm, 2));
  const float area = p.len_u * p.len_v * (ellipse ? M_PI_4_F : 1.0f);
  p.invarea = area > 0.0f ? (normalize_power ? 1.0f / area : 1.0f) : 0.0f;
  if (ellipse)
    p.invarea = -p.invarea;
  return p;
}

ccl_device_inline bool light_area_is_valid(const ccl_private KernelAreaLight *p)
{
  return p->len_u > 0.0f && p->len_v > 0.0f && !is_zero(make_float3(p->dir));
}

CCL_NAMESPACE_END
