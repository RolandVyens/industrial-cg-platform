/* SPDX-FileCopyrightText: 2026 Blender Authors
 * SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include "kernel/geom/object.h"
#include "kernel/globals.h"
#include "kernel/light/params.h"

CCL_NAMESPACE_BEGIN

/* Stack parameters only. Shader/linking identity stays in the native record;
 * no full KernelLight copy and no cached per-path transform/inverse. */
struct LightParams {
  const ccl_global KernelLight *source;
  float3 co;
  union {
    KernelSpotLight spot;
    KernelAreaLight area;
    KernelSunLight sun;
  };
  float time;
  bool valid;
};

ccl_device_inline bool light_has_motion(const ccl_global KernelLight *light)
{
  return (light->motion_descriptor &
          (LIGHT_MOTION_TRANSFORM | LIGHT_MOTION_SHAPE | LIGHT_MOTION_SUN)) != 0;
}

ccl_device_inline int light_motion_segment(const int count,
                                           const float time,
                                           ccl_private float *fraction)
{
  const float key = clamp(time, 0.0f, 1.0f) * (count - 1);
  const int index = min(int(key), count - 2);
  *fraction = key - index;
  return index;
}

ccl_device_inline float4 light_sun_rotation(KernelGlobals kg,
                                            const ccl_global KernelLight *light,
                                            const float time)
{
  const int count = light->motion_descriptor & LIGHT_MOTION_KEYS_MASK;
  if (!(light->motion_descriptor & LIGHT_MOTION_SUN) || count < 2)
    return make_float4(0, 0, 0, 1);
  float fraction;
  const int key = light_motion_segment(count, time, &fraction);
  const int offset = light->motion_offset + key * 4;
  const float4 a = make_float4(kernel_data_fetch(light_motion, offset),
                               kernel_data_fetch(light_motion, offset + 1),
                               kernel_data_fetch(light_motion, offset + 2),
                               kernel_data_fetch(light_motion, offset + 3));
  const float4 b = make_float4(kernel_data_fetch(light_motion, offset + 4),
                               kernel_data_fetch(light_motion, offset + 5),
                               kernel_data_fetch(light_motion, offset + 6),
                               kernel_data_fetch(light_motion, offset + 7));
  return quat_interpolate(a, b, fraction, motion_use_linear_quaternion());
}

ccl_device_inline float3 light_rotate(const float4 q, const float3 v)
{
  const float3 u = make_float3(q);
  return v + 2.0f * cross(u, cross(u, v) + q.w * v);
}

ccl_device_inline Transform light_motion_transform(KernelGlobals kg,
                                                   const ccl_global KernelLight *light,
                                                   const float time)
{
#ifdef __OBJECT_MOTION__
  if (light->motion_descriptor & LIGHT_MOTION_TRANSFORM)
    return object_fetch_transform_motion(kg, light->object_id, time);
#endif
  return object_fetch_transform(kg, light->object_id, OBJECT_TRANSFORM);
}

/* Intersections need center/radius, not a complete Transform or its inverse. */
ccl_device_inline float3 light_motion_center(KernelGlobals kg,
                                             const ccl_global KernelLight *light,
                                             const float time)
{
#ifdef __OBJECT_MOTION__
  if (light->motion_descriptor & LIGHT_MOTION_TRANSFORM) {
    const ccl_global KernelObject *object = &kernel_data_fetch(objects, light->object_id);
    float f;
    const int key = light_motion_segment(object->num_tfm_steps, time, &f);
    const ccl_global DecomposedTransform *keys = &kernel_data_fetch(object_motion,
                                                                    object->motion_offset + key);
    const float3 p = interp(make_float3(keys[0].y), make_float3(keys[1].y), f);
    if (!(light->motion_descriptor & LIGHT_MOTION_PIVOT))
      return p;
    const float3 a = make_float3(keys[0].z.z, keys[0].w.y, keys[0].w.z);
    const float3 b = make_float3(keys[1].z.z, keys[1].w.y, keys[1].w.z);
    const float4 q = quat_interpolate(keys[0].x, keys[1].x, f, motion_use_linear_quaternion());
    return p + light_rotate(q, interp(a, b, f));
  }
#endif
  return light->co;
}

ccl_device_inline bool light_motion_has_direction(KernelGlobals kg,
                                                  const ccl_global KernelLight *light,
                                                  const float time)
{
#ifdef __OBJECT_MOTION__
  if (light->motion_descriptor & LIGHT_MOTION_TRANSFORM) {
    const ccl_global KernelObject *object = &kernel_data_fetch(objects, light->object_id);
    float f;
    const int key = light_motion_segment(object->num_tfm_steps, time, &f);
    const ccl_global DecomposedTransform *keys = &kernel_data_fetch(object_motion,
                                                                    object->motion_offset + key);
    const float3 a = make_float3(keys[0].z.y, keys[0].w.x, keys[0].w.w);
    const float3 b = make_float3(keys[1].z.y, keys[1].w.x, keys[1].w.w);
    return !is_zero(interp(a, b, f));
  }
#endif
  return !is_zero(make_float3(light->spot.dir));
}

ccl_device_inline void light_prepare_static(const ccl_global KernelLight *source,
                                            const float time,
                                            ccl_private LightParams *p)
{
  p->source = source;
  p->co = source->co;
  p->time = time;
  p->valid = true;
  if (source->type == LIGHT_AREA) {
    p->area = source->area;
    p->valid = light_area_is_valid(&p->area);
  }
  else if (source->type == LIGHT_SUN)
    p->sun = source->sun;
  else if (source->type == LIGHT_POINT || source->type == LIGHT_SPOT) {
    p->spot = source->spot;
    if (source->type == LIGHT_SPOT)
      p->valid = !is_zero(make_float3(p->spot.dir));
  }
}

ccl_device_inline void light_prepare(KernelGlobals kg,
                                     const ccl_global KernelLight *source,
                                     const float time,
                                     ccl_private LightParams *p,
                                     const bool point_geometry_only = false,
                                     const bool atmosphere_geometry = false)
{
  light_prepare_static(source, time, p);
  if (!light_has_motion(source))
    return;
  const int flags = source->motion_descriptor;
  if (source->type == LIGHT_SUN) {
    p->co = light_rotate(light_sun_rotation(kg, source, time), source->co);
    return;
  }
  const int count = flags & LIGHT_MOTION_KEYS_MASK;
  float2 size = source->type == LIGHT_AREA ? zero_float2() : make_float2(p->spot.radius, 0);
  if (count) {
    const int width = source->type == LIGHT_AREA ? 2 : 1;
    float f = 0;
    const int key = count > 1 ? light_motion_segment(count, time, &f) : 0;
    const int offset = source->motion_offset + key * width;
    size.x = kernel_data_fetch(light_motion, offset);
    if (width == 2)
      size.y = kernel_data_fetch(light_motion, offset + 1);
    if (count > 1) {
      size.x = mix(size.x, kernel_data_fetch(light_motion, offset + width), f);
      if (width == 2)
        size.y = mix(size.y, kernel_data_fetch(light_motion, offset + 3), f);
    }
  }
  if (source->type == LIGHT_POINT || source->type == LIGHT_SPOT) {
    p->co = light_motion_center(kg, source, time);
    const KernelSpotLight shape = light_point_parameters(
        size.x, flags & LIGHT_MOTION_NORMALIZE, flags & LIGHT_MOTION_SPHERE);
    p->spot.radius = shape.radius;
    p->spot.eval_fac = shape.eval_fac;
    p->spot.is_sphere = shape.is_sphere;
    if (source->type == LIGHT_SPOT) {
      if (point_geometry_only)
        p->valid = light_motion_has_direction(kg, source, time);
      else {
        const Transform tfm = light_motion_transform(kg, source, time);
        light_spot_geometry(&p->spot, &tfm);
        if (atmosphere_geometry)
          light_spot_atmosphere_geometry(&p->spot, &tfm);
        p->valid = !is_zero(make_float3(p->spot.dir));
      }
    }
  }
  else if (source->type == LIGHT_AREA) {
    const Transform tfm = light_motion_transform(kg, source, time);
    const KernelAreaLight geometry = light_area_geometry(
        &tfm, size, flags & LIGHT_MOTION_ELLIPSE, flags & LIGHT_MOTION_NORMALIZE);
    const float spread = p->area.tan_half_spread, normalization = p->area.normalize_spread;
    p->area = geometry;
    p->area.tan_half_spread = spread;
    p->area.normalize_spread = normalization;
    p->co = make_float3(tfm.x.w, tfm.y.w, tfm.z.w);
    p->valid = light_area_is_valid(&p->area);
  }
}

/* Inverse preparation is paid only by Spot attenuation/segments and local UV. */
ccl_device_inline Transform lamp_get_inverse_transform(KernelGlobals kg,
                                                       const ccl_private LightParams *p)
{
  if (p->source->type == LIGHT_SUN) {
    Transform inverse = object_fetch_transform(kg, p->source->object_id, OBJECT_INVERSE_TRANSFORM);
    if (p->source->motion_descriptor & LIGHT_MOTION_SUN) {
      const float4 q = light_sun_rotation(kg, p->source, p->time);
      const float3 u = light_rotate(q, make_float3(inverse.x));
      const float3 v = light_rotate(q, make_float3(inverse.y));
      inverse.x = make_float4(u, inverse.x.w);
      inverse.y = make_float4(v, inverse.y.w);
    }
    return inverse;
  }
  if (p->source->motion_descriptor & LIGHT_MOTION_TRANSFORM)
    return transform_inverse(light_motion_transform(kg, p->source, p->time));
  return object_fetch_transform(kg, p->source->object_id, OBJECT_INVERSE_TRANSFORM);
}

CCL_NAMESPACE_END
