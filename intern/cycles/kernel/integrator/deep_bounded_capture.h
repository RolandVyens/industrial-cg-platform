/* SPDX-FileCopyrightText: 2026 Blender Authors
 * SPDX-License-Identifier: Apache-2.0 */

#pragma once

#if __DEEP_BOUNDED_POLICY__ > 0

#  include "kernel/camera/camera.h"
#  include "kernel/integrator/deep_bounded_records.h"
#  include "kernel/integrator/state_util.h"

CCL_NAMESPACE_BEGIN

constexpr bool deep_bounded_physical = __DEEP_BOUNDED_POLICY__ == 3;
using DeepCaptureRecord = DeepBoundedRecord<deep_bounded_physical>;

ccl_device_forceinline const DeepBoundedBinding &deep_bounded_binding(KernelGlobals kg)
{
#  ifdef __KERNEL_CPU__
  return *kg->deep_bounded;
#  else
  (void)kg;
  return kernel_integrator_state.deep_bounded;
#  endif
}

ccl_device_forceinline IntegratorState deep_bounded_write_state(ConstIntegratorState state)
{
#  ifdef __KERNEL_CPU__
  /* Native CPU owns mutable path states; Film exposes a const view of them. */
  return const_cast<IntegratorStateCPU *>(state);
#  else
  return state;
#  endif
}

ccl_device_forceinline uint32_t deep_bounded_slot(const uint32_t source)
{
  return source & DEEP_BOUNDED_SLOT_MASK;
}

ccl_device_forceinline DeepBoundedSourceKind deep_bounded_kind(const uint32_t source)
{
  return DeepBoundedSourceKind(source >> 30);
}

ccl_device_forceinline bool deep_bounded_active(KernelGlobals kg)
{
#  ifdef __KERNEL_CPU__
  return kg->deep_bounded && deep_bounded_binding(kg).packet_device != 0;
#  else
  return deep_bounded_binding(kg).packet_device != 0;
#  endif
}

ccl_device_forceinline bool deep_bounded_camera_chain(KernelGlobals kg, ConstIntegratorState state)
{
  return deep_bounded_active(kg) &&
         (INTEGRATOR_STATE(state, path, visibility) & PATH_RAY_VISIBILITY_CAMERA) &&
         !(INTEGRATOR_STATE(state, path, flag) & PATH_RAY_SHADOW_CATCHER_PASS) &&
         deep_bounded_kind(INTEGRATOR_STATE(state, path, deep_bounded_slot_kind)) !=
             DeepBoundedSourceKind::EXCLUDED;
}

ccl_device_forceinline bool deep_bounded_camera_pixel(KernelGlobals kg,
                                                      ccl_private int &x,
                                                      ccl_private int &y)
{
  const auto &binding = deep_bounded_binding(kg);
  if (!binding.native_active_map) {
    return true;
  }
  const auto &control = *deep_bounded_ptr<const DeepBoundedPacketControl>(binding.packet_device);
  if (!control.native_columns) {
    return true;
  }
  const uint32_t rank = uint32_t(y) * control.native_columns + uint32_t(x);
  if (rank >= control.native_count) {
    return false; /* Padding in the last row of the scheduling grid. */
  }
  const uint32_t pixel = deep_bounded_ptr<const uint32_t>(binding.native_active_map)[rank];
  x = control.native_x + int(pixel % control.native_width);
  y = control.native_y + int(pixel / control.native_width);
  return true;
}

ccl_device_forceinline void deep_bounded_bind_camera(
    KernelGlobals kg, IntegratorState state, const int x, const int y, const int scheduled_sample)
{
  if (!deep_bounded_active(kg)) {
    return;
  }
  const auto &binding = deep_bounded_binding(kg);
  const auto &control = *deep_bounded_ptr<const DeepBoundedPacketControl>(binding.packet_device);
  const auto &packet = control.packet;
  const uint32_t dx = uint32_t(x) - uint32_t(packet.owned_x);
  const uint32_t dy = uint32_t(y) - uint32_t(packet.owned_y);
  uint32_t source = deep_bounded_source(0, DeepBoundedSourceKind::EXCLUDED);
  if (dx < packet.owned_w && dy < packet.owned_h) {
    const uint32_t sample = uint32_t(scheduled_sample) - uint32_t(packet.start_sample);
    if (sample < packet.num_samples) {
      const uint32_t pixel = dy * packet.owned_pitch + dx;
      const uint32_t rank = control.root_pitch == packet.plane_pitch ?
                                pixel :
                                deep_bounded_ptr<const uint32_t>(binding.active_map)[2 + pixel];
      if (rank < control.root_pitch) {
        const uint32_t root = rank * packet.num_samples + sample;
        source = deep_bounded_source(root, DeepBoundedSourceKind::UNBOUND);
      }
      else {
        deep_bounded_error(packet.status_ptr, DEEP_BOUNDED_RANGE);
      }
    }
    else {
      deep_bounded_error(packet.status_ptr, DEEP_BOUNDED_RANGE);
    }
  }
  INTEGRATOR_STATE_WRITE(deep_bounded_write_state(state), path, deep_bounded_slot_kind) = source;
#  if defined(__KERNEL_GPU__) && (__DEEP_BOUNDED_POLICY__ == 1 || __DEEP_BOUNDED_POLICY__ == 2)
  if (control.track_camera && deep_bounded_kind(source) != DeepBoundedSourceKind::EXCLUDED) {
    atomic_fetch_and_add_uint32(&kernel_integrator_state.queue_counter->deep_bounded_camera_live, 1);
  }
#  endif
#  if __DEEP_BOUNDED_POLICY__ == 3
  INTEGRATOR_STATE_WRITE(deep_bounded_write_state(state), path, deep_bounded_anchor_z) = 0.0f;
#  endif
}

ccl_device_forceinline void deep_bounded_retry_raster(KernelGlobals kg,
                                                      ConstIntegratorState state,
                                                      ccl_private int &x,
                                                      ccl_private int &y)
{
  if (!deep_bounded_active(kg)) {
    return;
  }
  const uint32_t source = INTEGRATOR_STATE(state, path, deep_bounded_slot_kind);
  const auto &binding = deep_bounded_binding(kg);
  const auto &control = *deep_bounded_ptr<const DeepBoundedPacketControl>(binding.packet_device);
  if (deep_bounded_kind(source) != DeepBoundedSourceKind::EXCLUDED) {
    const auto &packet = control.packet;
    const uint32_t rank = deep_bounded_slot(source) / packet.num_samples;
    const uint32_t pixel = control.root_pitch == packet.plane_pitch ?
                               rank :
                               deep_bounded_ptr<const uint32_t>(binding.active_map)[
                                   2 + uint64_t(packet.plane_pitch) + rank];
    x = packet.owned_x + int(pixel % packet.owned_pitch);
    y = packet.owned_y + int(pixel / packet.owned_pitch);
  }
  else if (control.native_columns) {
    /* A packed halo ray has native Film identity but no owned Deep slot. */
    const int64_t first = int64_t(control.native_offset) + control.native_x +
                          int64_t(control.native_y) * control.native_stride;
    const uint32_t offset = uint32_t(
        int64_t(INTEGRATOR_STATE(state, path, render_pixel_index)) - first);
    x = control.native_x + int(offset % control.native_stride);
    y = control.native_y + int(offset / control.native_stride);
  }
}

ccl_device_forceinline void deep_bounded_camera_success(KernelGlobals kg,
                                                        ConstIntegratorState state)
{
  if (!deep_bounded_active(kg)) {
    return;
  }
  const uint32_t source = INTEGRATOR_STATE(state, path, deep_bounded_slot_kind);
  if (deep_bounded_kind(source) == DeepBoundedSourceKind::UNBOUND) {
    uint32_t &header = deep_bounded_ptr<uint32_t>(
        deep_bounded_binding(kg).headers)[deep_bounded_slot(source)];
    header = DEEP_BOUNDED_VALID;
  }
}

/* Kept out of the hot shading frame. The bounded scratch exists only when a
 * raw chain has reached capacity. Pressure writes never escape this camera. */
static __device__ __noinline__ uint32_t deep_bounded_make_raw_room(const DeepBoundedBinding &b,
                                                                  const uint32_t root)
{
  DeepCaptureRecord candidates[DEEP_BOUNDED_K];
  float prefix = 0.0f;
  for (uint32_t i = 0; i < DEEP_BOUNDED_K; ++i) {
    auto &record = candidates[i];
    record = deep_bounded_load<deep_bounded_physical>(b.raw, root + uint64_t(i) * b.packet.root_capacity);
    const float q = (1.0f - prefix) * record.alpha;
    record.alpha = q;
    prefix = deep_bounded_unit(prefix + q);
  }
  if constexpr (deep_bounded_physical) {
    /* Keep one same-camera fallback alive until all of its shadow producers complete.
     * Ordinary exact-depth fog records are still preferred by the late writer. */
    for (uint32_t i = 0; i < DEEP_BOUNDED_K; ++i) {
      if (deep_bounded_atmosphere_source(candidates[i])) {
        candidates[i].normal = DEEP_BOUNDED_ATMOSPHERE_RAW_ANCHOR;
        break;
      }
    }
  }
  uint32_t count = DEEP_BOUNDED_K;
  DeepCaptureRecord terminal = {};
  const bool has_terminal = deep_bounded_take_terminal(candidates, count, terminal);
  const uint32_t finite = deep_bounded_reduce(candidates,
                                               count,
                                               b.raw,
                                               root,
                                               b.packet.root_capacity,
                                               DEEP_BOUNDED_K - 1 - uint32_t(has_terminal),
                                               b.merge,
                                               false,
                                               b.packet.status_ptr);
  return has_terminal && (finite || !count) ?
             deep_bounded_publish_terminal(b.raw, root, b.packet.root_capacity, finite, terminal) :
             finite;
}

ccl_device_forceinline void deep_bounded_set_source(ConstIntegratorState state,
                                                     const uint32_t root,
                                                     const DeepBoundedSourceKind kind,
                                                     const float anchor)
{
#  if __DEEP_BOUNDED_POLICY__ == 3
  INTEGRATOR_STATE_WRITE(deep_bounded_write_state(state), path, deep_bounded_anchor_z) = anchor;
#  else
  (void)anchor;
#  endif
  INTEGRATOR_STATE_WRITE(deep_bounded_write_state(state), path, deep_bounded_slot_kind) =
      deep_bounded_source(root, kind);
}

ccl_device_forceinline bool deep_bounded_append(KernelGlobals kg,
                                                ConstIntegratorState state,
                                                const DeepBoundedSourceKind kind,
                                                ccl_private DeepCaptureRecord &record,
                                                const bool bind_source = true)
{
  const auto &binding = deep_bounded_binding(kg);
  if (!(record.z > 0.0f && record.z_back >= record.z && isfinite(record.z_back) &&
        isfinite(record.alpha)))
  {
    deep_bounded_error(binding.packet.status_ptr, DEEP_BOUNDED_NUMERIC);
    return false;
  }
  if (!binding.raw.shader && !deep_bounded_identity_fits(record)) {
    deep_bounded_error(binding.packet.status_ptr, DEEP_BOUNDED_LAYOUT);
    return false;
  }
  const uint32_t root = deep_bounded_slot(INTEGRATOR_STATE(state, path, deep_bounded_slot_kind));
  const uint64_t stride = binding.packet.root_capacity;
  uint32_t &header = deep_bounded_ptr<uint32_t>(binding.headers)[root];
  if (!(header & DEEP_BOUNDED_VALID)) {
    deep_bounded_error(binding.packet.status_ptr, DEEP_BOUNDED_RANGE);
    return false;
  }
  uint32_t count = header & DEEP_BOUNDED_COUNT_MASK;
  if (bind_source && kind == DeepBoundedSourceKind::VOLUME && record.z_back > record.z &&
      count != 0) {
    const uint64_t previous = root + uint64_t(count - 1) * stride;
    const float previous_end = deep_bounded_ptr<const float>(binding.raw.z_back)[previous];
    /* Camera volume spans are successive even when the continuation ray starts
     * slightly inside the preceding surface or volume boundary after rounding. */
    if (previous_end > record.z && previous_end != DEEP_BOUNDED_WORLD_TERMINAL &&
        (previous_end <= record.z_back || previous_end == nextafterf(record.z_back, FLT_MAX)))
    {
      record.z = previous_end;
      record.z_back = fmaxf(record.z_back, previous_end);
    }
  }
  if (deep_bounded_terminal(record.object, record.shader, record.z, record.z_back)) {
    const uint64_t existing = deep_bounded_terminal_index(binding.raw, root, stride, count);
    if (existing != UINT64_MAX) {
      auto terminal = deep_bounded_load<deep_bounded_physical>(binding.raw, existing);
      terminal.alpha = fmaf(1.0f - terminal.alpha, record.alpha, terminal.alpha);
      deep_bounded_store(binding.raw, existing, terminal);
      if (bind_source) {
        deep_bounded_set_source(state, root, kind, record.z_back);
      }
      return true;
    }
  }
  if (count == DEEP_BOUNDED_K) {
    count = deep_bounded_make_raw_room(binding, root);
    if (!count) {
      return false;
    }
  }
  uint32_t slot = count;
  const float *fronts = deep_bounded_ptr<const float>(binding.raw.z);
  while (slot && fronts[root + uint64_t(slot - 1) * stride] > record.z) {
    const auto previous = deep_bounded_load<deep_bounded_physical>(
        binding.raw, root + uint64_t(slot - 1) * stride);
    deep_bounded_store(binding.raw, root + uint64_t(slot) * stride, previous);
    --slot;
  }
#  if __DEEP_BOUNDED_POLICY__ == 3
  const bool ordered_ends = deep_bounded_ordered_end_insert(binding.raw,
                                                            root,
                                                            stride,
                                                            count,
                                                            slot,
                                                            record.z_back,
                                                            (header & DEEP_BOUNDED_ORDERED_ENDS) !=
                                                                0);
  if (bind_source && (record.object & DEEP_BOUNDED_ELIGIBLE)) {
    float *pending = deep_bounded_ptr<float>(binding.no_anchor) + uint64_t(root) * 3;
    for (int c = 0; c < 3; ++c) {
      record.rgb[c] = pending[c];
      pending[c] = 0.0f;
    }
  }
#  endif
  deep_bounded_store(binding.raw, root + uint64_t(slot) * stride, record);
#  if __DEEP_BOUNDED_POLICY__ == 3
  header = (header & ~(DEEP_BOUNDED_COUNT_MASK | DEEP_BOUNDED_ORDERED_ENDS)) | (count + 1) |
           (ordered_ends ? DEEP_BOUNDED_ORDERED_ENDS : 0u);
#  else
  header = (header & ~DEEP_BOUNDED_COUNT_MASK) | (count + 1);
#  endif
  if (bind_source) {
    deep_bounded_set_source(state, root, kind, record.z_back);
  }
  return true;
}

/* The native interval has already collected its emission by the time the
 * transmitted ray reaches the Atmosphere endpoint. Split that same modeled
 * optical interval instead of publishing an overlapping second interval. */
ccl_device_noinline bool deep_bounded_take_atmosphere_overlap(
    KernelGlobals kg,
    ConstIntegratorState state,
    const float z,
    const float z_back,
    ccl_private DeepCaptureRecord &native,
    ccl_private float &transmission)
{
  const auto &binding = deep_bounded_binding(kg);
  const uint32_t root = deep_bounded_slot(INTEGRATOR_STATE(state, path, deep_bounded_slot_kind));
  const uint64_t stride = binding.packet.root_capacity;
  uint32_t &header = deep_bounded_ptr<uint32_t>(binding.headers)[root];
  const uint32_t count = header & DEEP_BOUNDED_COUNT_MASK;
  for (uint32_t j = count; j > 0; --j) {
    const uint64_t slot = root + uint64_t(j - 1) * stride;
    const auto record = deep_bounded_load<deep_bounded_physical>(binding.raw, slot);
    if (record.object != (DEEP_BOUNDED_NONSURFACE | DEEP_BOUNDED_ELIGIBLE) ||
        record.shader != 0 || !(record.z_back > record.z))
    {
      continue;
    }
    const float front_slop = nextafterf(fmaxf(record.z, z), FLT_MAX) - fmaxf(record.z, z);
    const float back_slop = nextafterf(fmaxf(record.z_back, z_back), FLT_MAX) -
                            fmaxf(record.z_back, z_back);
    if (fabsf(record.z - z) > 2.0f * front_slop ||
        fabsf(record.z_back - z_back) > 2.0f * back_slop)
    {
      continue;
    }

    transmission = 1.0f - record.alpha;
    if (binding.has_holdout && transmission > 0.0f) {
      float *mq = deep_bounded_ptr<float>(binding.holdout_mq) + uint64_t(root) * 2;
      const float incoming = fmaxf(mq[0], (mq[0] + mq[1]) / transmission - mq[1]);
      if (incoming > 0.0f) {
        transmission = deep_bounded_unit(mq[0] / incoming);
        mq[0] = incoming;
      }
    }
    native = record;
    for (uint32_t n = j; n < count; ++n) {
      deep_bounded_store(binding.raw,
                         root + uint64_t(n - 1) * stride,
                         deep_bounded_load<deep_bounded_physical>(
                             binding.raw, root + uint64_t(n) * stride));
    }
    header = (header & ~DEEP_BOUNDED_COUNT_MASK) | (count - 1);
    return true;
  }
  return false;
}

ccl_device_forceinline bool deep_bounded_atmosphere_active(KernelGlobals kg)
{
  const float4 color = kernel_data.atmosphere_volume.attenuation_color;
  return kernel_data.atmosphere_volume.enabled &&
         kernel_data.atmosphere_volume.camera_visibility > 0.0f &&
         (kernel_data.atmosphere_volume.density > 0.0f ||
          kernel_data.atmosphere_volume.density_program_shader != SHADER_NONE ||
          (kernel_data.atmosphere_volume.attenuation > 0.0f &&
           (color.x < 1.0f || color.y < 1.0f || color.z < 1.0f)));
}

ccl_device_forceinline float deep_bounded_surface_alpha(KernelGlobals kg,
                                                        ConstIntegratorState state,
                                                        const float t,
                                                        const float h)
{
  const auto &binding = deep_bounded_binding(kg);
  if (!binding.has_holdout) {
    return deep_bounded_unit(1.0f - t);
  }
  const uint32_t root = deep_bounded_slot(INTEGRATOR_STATE(state, path, deep_bounded_slot_kind));
  float *mq = deep_bounded_ptr<float>(binding.holdout_mq) + uint64_t(root) * 2;
  const float m = mq[0];
  const float l = m + mq[1];
  const float a = l > 0.0f ? deep_bounded_unit(m * (1.0f - t - h) / l) : 0.0f;
  mq[1] += m * h;
  mq[0] = m * t;
  return a;
}

ccl_device_forceinline float deep_bounded_ray_depth(KernelGlobals kg,
                                                      const float3 origin,
                                                      const float3 direction,
                                                      const float t)
{
  /* Volume and surface capture are compiled with different contraction flags.
   * Evaluate the same ray endpoint with explicit rounding in both kernels. */
  const float3 point = make_float3(fmaf(direction.x, t, origin.x),
                                   fmaf(direction.y, t, origin.y),
                                   fmaf(direction.z, t, origin.z));
  if (kernel_data.cam.type == CAMERA_PERSPECTIVE || kernel_data.cam.type == CAMERA_ORTHOGRAPHIC) {
    const float4 z = kernel_data.cam.worldtocamera.z;
    return fmaf(z.x, point.x, fmaf(z.y, point.y, fmaf(z.z, point.z, z.w)));
  }
  const float3 offset = point - camera_position(kg);
  return sqrtf(fmaf(offset.x, offset.x, fmaf(offset.y, offset.y, offset.z * offset.z)));
}

ccl_device_forceinline void deep_bounded_surface(KernelGlobals kg,
                                                 ConstIntegratorState state,
                                                 const ccl_private ShaderData *sd,
                                                 const Spectrum transparency,
                                                 const Spectrum holdout,
                                                 const bool source_eligible)
{
  const float3 t_rgb = spectrum_to_rgb(transparency);
  const float3 h_rgb = spectrum_to_rgb(holdout);
  const float tx = deep_bounded_unit(t_rgb.x);
  const float ty = deep_bounded_unit(t_rgb.y);
  const float tz = deep_bounded_unit(t_rgb.z);
  const float3 surface_t = make_float3(tx, ty, tz);
  const float3 surface_h = make_float3(fminf(deep_bounded_unit(h_rgb.x), 1.0f - tx),
                                      fminf(deep_bounded_unit(h_rgb.y), 1.0f - ty),
                                      fminf(deep_bounded_unit(h_rgb.z), 1.0f - tz));
  float t = (tx + ty + tz) * (1.0f / 3.0f);
  float h = fminf(1.0f - t, average(surface_h));
  if (deep_bounded_atmosphere_active(kg)) {
    const float3 incoming = max(spectrum_to_rgb(INTEGRATOR_STATE(state, path, throughput)),
                                zero_float3());
    const float sum = reduce_add(incoming);
    if (sum > 0.0f && isfinite(sum)) {
      t = deep_bounded_unit(reduce_add(incoming * surface_t) / sum);
      h = fminf(1.0f - t, reduce_add(incoming * surface_h) / sum);
    }
  }
  const float a = deep_bounded_surface_alpha(kg, state, t, h);
#  if __DEEP_BOUNDED_POLICY__ == 1
  if (a == 0.0f) {
    return;
  }
#  endif
  /* Full holdout terminates this source. Do not retain a false Surface source
   * if scalar transparency/holdout subtraction leaves a rounding residual. */
  if (!source_eligible) {
    return;
  }
  if (sd->object < 0 || uint32_t(sd->object) >= DEEP_BOUNDED_NONSURFACE) {
    deep_bounded_error(deep_bounded_binding(kg).packet.status_ptr, DEEP_BOUNDED_RANGE);
    return;
  }
  DeepCaptureRecord record = {};
  /* Use the same ray equation as the neighboring Volume endpoint. A refined
   * surface position can move one float ULP inside its preceding interval. */
  Intersection isect;
  integrator_state_read_isect(state, &isect);
  Ray ray;
  integrator_state_read_ray(state, &ray);
  record.z = record.z_back = deep_bounded_ray_depth(kg, ray.P, ray.D, isect.t);
  record.alpha = a;
  record.object = uint32_t(sd->object) | DEEP_BOUNDED_ELIGIBLE;
  record.shader = uint32_t(sd->shader);
  record.normal = deep_bounded_pack_normal(sd->Ng.x, sd->Ng.y, sd->Ng.z);
  deep_bounded_append(kg, state, DeepBoundedSourceKind::POINT, record);
}

ccl_device_forceinline void deep_bounded_emissive_point(KernelGlobals kg,
                                                        IntegratorState state,
                                                        const float depth,
                                                        const uint32_t object,
                                                        const uint32_t shader,
                                                        const uint32_t normal)
{
  if (deep_bounded_camera_chain(kg, state)) {
    DeepCaptureRecord record = {};
    record.z = record.z_back = depth;
    record.object = object | DEEP_BOUNDED_ELIGIBLE;
    record.shader = shader;
    record.normal = normal;
    deep_bounded_append(kg, state, DeepBoundedSourceKind::POINT, record);
  }
}

ccl_device_forceinline bool deep_bounded_world(KernelGlobals kg, ConstIntegratorState state)
{
#  ifdef __VOLUME__
  return kernel_data.background.volume_shader != SHADER_NONE &&
         INTEGRATOR_STATE_ARRAY(state, volume_stack, 0, object) ==
             kernel_data.background.object_index &&
         INTEGRATOR_STATE_ARRAY(state, volume_stack, 0, shader) ==
             kernel_data.background.volume_shader;
#  else
  (void)kg;
  (void)state;
  return false;
#  endif
}

ccl_device_forceinline bool deep_bounded_world_terminal(KernelGlobals kg,
                                                         ConstIntegratorState state,
                                                         const float alpha)
{
  DeepCaptureRecord record = {};
  record.z = record.z_back = DEEP_BOUNDED_WORLD_TERMINAL;
  record.alpha = alpha;
  record.object = DEEP_BOUNDED_NONSURFACE | DEEP_BOUNDED_ELIGIBLE;
  record.shader = 1;
  return deep_bounded_append(kg, state, DeepBoundedSourceKind::POINT, record);
}

ccl_device_forceinline void deep_bounded_background(KernelGlobals kg,
                                                    ConstIntegratorState state,
                                                    const bool colour_only = false)
{
  if (!deep_bounded_camera_chain(kg, state)) {
    return;
  }
  if (deep_bounded_world(kg, state)) {
    const float alpha = colour_only ? 0.0f : deep_bounded_surface_alpha(kg, state, 0.0f, 0.0f);
    if (__DEEP_BOUNDED_POLICY__ >= 2 || alpha != 0.0f) {
      deep_bounded_world_terminal(kg, state, alpha);
    }
    return;
  }
  Ray ray;
  integrator_state_read_ray(state, &ray);
  const float t = ray.tmax;
  if (!(t >= ray.tmin && t < FLT_MAX && isfinite(t))) {
    deep_bounded_error(deep_bounded_binding(kg).packet.status_ptr, DEEP_BOUNDED_NUMERIC);
    return;
  }
  DeepCaptureRecord record = {};
  record.z = record.z_back = deep_bounded_ray_depth(kg, ray.P, ray.D, t);
  record.alpha = colour_only ? 0.0f : deep_bounded_surface_alpha(kg, state, 0.0f, 0.0f);
  record.object = DEEP_BOUNDED_NONSURFACE | DEEP_BOUNDED_ELIGIBLE;
  record.shader = 1;
  deep_bounded_append(kg, state, DeepBoundedSourceKind::POINT, record);
}

enum DeepBoundedVolumeReason : uint32_t {
  BOUNDED_VOLUME_INACTIVE,
  BOUNDED_VOLUME_TRACKING,
  BOUNDED_VOLUME_INTERVAL,
  BOUNDED_VOLUME_ZERO_EVENT,
  /* event_t holds the neutral extinction coefficient for this reason. */
  BOUNDED_VOLUME_HOMOGENEOUS_OPEN,
};

ccl_device_forceinline bool deep_bounded_commit_open_volume(
    KernelGlobals kg,
    ConstIntegratorState state,
    const ccl_private Ray *ray,
    const float sigma,
    const float alpha,
    const bool has_radiance,
    ccl_private float &terminal_fraction)
{
  if (sigma > 0.0f && isfinite(sigma)) {
    const float z = deep_bounded_ray_depth(kg, ray->P, ray->D, ray->tmin);
    const float safe_back = nextafterf(DEEP_BOUNDED_WORLD_TERMINAL, 0.0f);
    if (z > 0.0f && z < safe_back) {
      float dz = 1.0f; /* Unit direction gives a conservative bound for radial cameras. */
      if (kernel_data.cam.type == CAMERA_PERSPECTIVE || kernel_data.cam.type == CAMERA_ORTHOGRAPHIC) {
        const Transform worldtocamera = kernel_data.cam.worldtocamera;
        dz = transform_direction(&worldtocamera, ray->D).z;
      }
      if (dz > 0.0f) {
        constexpr float optical_depth = 6.238324625f; /* ln(512). */
        const float length = fminf(optical_depth / sigma, (safe_back - z) / dz);
        const float back = deep_bounded_ray_depth(kg, ray->P, ray->D, ray->tmin + length);
        if (length > 0.0f && isfinite(length) && back >= z && back < DEEP_BOUNDED_WORLD_TERMINAL) {
          /* Normalize against the same finite sentinel used by native transmittance. */
          const float full = -expm1f(-sigma * (ray->tmax - ray->tmin));
          const float part = -expm1f(-sigma * length);
          const float fraction = full > 0.0f ? deep_bounded_unit(part / full) : 0.0f;
          DeepCaptureRecord record = {};
          record.z = z;
          record.z_back = back;
          record.alpha = alpha * fraction;
          record.object = DEEP_BOUNDED_NONSURFACE | DEEP_BOUNDED_ELIGIBLE;
          const float rest_alpha = record.alpha < 1.0f ?
                                       deep_bounded_unit((alpha - record.alpha) /
                                                         (1.0f - record.alpha)) :
                                       0.0f;
          if (record.alpha > 0.0f || (has_radiance && fraction > 0.0f)) {
            if (!deep_bounded_append(kg, state, DeepBoundedSourceKind::VOLUME, record)) {
              return false;
            }
            if (rest_alpha > 0.0f || (has_radiance && fraction < 1.0f)) {
              if (!deep_bounded_world_terminal(kg, state, rest_alpha)) {
                return false;
              }
              const uint32_t root = deep_bounded_slot(
                  INTEGRATOR_STATE(state, path, deep_bounded_slot_kind));
              deep_bounded_set_source(state, root, DeepBoundedSourceKind::VOLUME, record.z_back);
              terminal_fraction = 1.0f - fraction;
            }
            return true;
          }
        }
      }
    }
  }
  return (alpha > 0.0f || has_radiance) && deep_bounded_world_terminal(kg, state, alpha);
}

ccl_device_forceinline bool deep_bounded_commit_volume(KernelGlobals kg,
                                                       ConstIntegratorState state,
                                                       const ccl_private Ray *ray,
                                                       const ccl_private ShaderData *sd,
                                                       const DeepBoundedBridge &bridge,
                                                       const Spectrum throughput,
                                                       const bool scattered,
                                                       const float scatter_t,
                                                       const bool has_radiance,
                                                       ccl_private float &terminal_fraction)
{
  if (!deep_bounded_camera_chain(kg, state)) {
    /* Indirect whole contributions keep their earlier real surface/volume source. */
    return true;
  }
  const bool world = deep_bounded_world(kg, state);
  const bool analytic = bridge.reason == BOUNDED_VOLUME_HOMOGENEOUS_OPEN;
  if ((!world && sd->object == OBJECT_NONE) ||
      (!analytic && bridge.reason != BOUNDED_VOLUME_INTERVAL &&
       bridge.reason != BOUNDED_VOLUME_ZERO_EVENT))
  {
    return false;
  }
  const auto &binding = deep_bounded_binding(kg);
  const uint32_t flags = INTEGRATOR_STATE(state, path, flag);
  const bool terminated = (flags & PATH_RAY_TERMINATE_IN_NEXT_VOLUME) ||
                          INTEGRATOR_STATE(state, path, continuation_probability) == 0.0f;
  const float incoming = average(INTEGRATOR_STATE(state, path, throughput));
  const float outgoing = average(throughput);
  const float event_t = scattered ? scatter_t : analytic ? FLT_MAX : bridge.event_t;
  if (!isfinite(event_t) || (!scattered && (!isfinite(incoming) || !isfinite(outgoing)))) {
    deep_bounded_error(binding.packet.status_ptr, DEEP_BOUNDED_NUMERIC);
    return false;
  }
  /* Native scatter ends the transparent camera path. Its sampled depth
   * supplies the coverage event. On transmission use the native weighted
   * throughput which can actually contribute transparency at the background. */
  const float t = scattered || terminated ? 0.0f :
                  incoming > 0.0f ? deep_bounded_unit(outgoing / incoming) : 1.0f;
  if (t == 1.0f &&
      (__DEEP_BOUNDED_POLICY__ == 1 || !bridge.has_extinction || !has_radiance))
  {
    /* A transmitted sample can carry radiance from a medium with real
     * extinction even when this draw contributes no opacity. */
    return false;
  }
  if (world && (event_t == FLT_MAX ||
                (!scattered && ray->tmax == FLT_MAX &&
                 bridge.reason == BOUNDED_VOLUME_INTERVAL)))
  {
    const float alpha = deep_bounded_surface_alpha(kg, state, t, 0.0f);
    return deep_bounded_commit_open_volume(
        kg, state, ray, analytic ? bridge.event_t : 0.0f, alpha, has_radiance, terminal_fraction);
  }
  const float end = fminf(ray->tmax, fmaxf(ray->tmin, event_t));
  const bool coverage_event = scattered || terminated || bridge.reason == BOUNDED_VOLUME_ZERO_EVENT;
  const float begin = coverage_event ? end : ray->tmin;
  DeepCaptureRecord record = {};
  record.z = deep_bounded_ray_depth(kg, ray->P, ray->D, begin);
  record.z_back = deep_bounded_ray_depth(kg, ray->P, ray->D, end);
  record.alpha = deep_bounded_surface_alpha(kg, state, deep_bounded_unit(t), 0.0f);
  record.object = DEEP_BOUNDED_NONSURFACE | DEEP_BOUNDED_ELIGIBLE;
  return deep_bounded_append(kg, state, DeepBoundedSourceKind::VOLUME, record);
}

#  if __DEEP_BOUNDED_POLICY__ == 3
struct DeepBoundedFilmSource {
  uint32_t source = deep_bounded_source(0, DeepBoundedSourceKind::EXCLUDED);
  float anchor = 0.0f;
  float terminal_fraction = 0.0f;
};

ccl_device_forceinline DeepBoundedFilmSource deep_bounded_film_source(KernelGlobals kg,
                                                                      ConstIntegratorState state,
                                                                      const bool permit = true)
{
  if (!deep_bounded_active(kg) || !permit ||
      (INTEGRATOR_STATE(state, path, flag) & PATH_RAY_SHADOW_CATCHER_PASS))
  {
    return {};
  }
  return {INTEGRATOR_STATE(state, path, deep_bounded_slot_kind),
          INTEGRATOR_STATE(state, path, deep_bounded_anchor_z)};
}

ccl_device_forceinline DeepBoundedFilmSource
deep_bounded_film_source(KernelGlobals kg, ConstIntegratorShadowState state)
{
  if (!deep_bounded_active(kg) ||
      (INTEGRATOR_STATE(state, shadow_path, flag) & PATH_RAY_SHADOW_CATCHER_PASS))
  {
    return {};
  }
  return {INTEGRATOR_STATE(state, shadow_path, deep_bounded_slot_kind),
          INTEGRATOR_STATE(state, shadow_path, deep_bounded_anchor_z)};
}

ccl_device_forceinline void deep_bounded_write_rgb(KernelGlobals kg,
                                                   const DeepBoundedFilmSource source,
                                                   const Spectrum contribution)
{
  const auto kind = deep_bounded_kind(source.source);
  if (kind == DeepBoundedSourceKind::EXCLUDED || is_zero(contribution)) {
    return;
  }
  const auto &b = deep_bounded_binding(kg);
  const uint32_t root = deep_bounded_slot(source.source);
  const float3 rgb = spectrum_to_rgb(contribution);
  if (root >= b.packet.root_capacity || !isfinite(rgb.x) || !isfinite(rgb.y) || !isfinite(rgb.z)) {
    deep_bounded_error(b.packet.status_ptr, DEEP_BOUNDED_NUMERIC);
    return;
  }
  const uint32_t header = deep_bounded_ptr<const uint32_t>(b.headers)[root];
  const uint32_t count = header & DEEP_BOUNDED_COUNT_MASK;
  const uint64_t best = deep_bounded_rgb_source_index_ordered(
      b.raw,
      root,
      b.packet.root_capacity,
      count,
      kind,
      source.anchor,
      (header & DEEP_BOUNDED_ORDERED_ENDS) != 0);
  if (best != UINT64_MAX) {
    auto &record = deep_bounded_ptr<DeepBoundedRGBA>(b.raw.rgba)[best];
    atomicAdd(&record.r, rgb.x);
    atomicAdd(&record.g, rgb.y);
    atomicAdd(&record.b, rgb.z);
  }
  else {
    float *pending = deep_bounded_ptr<float>(b.no_anchor) + uint64_t(root) * 3;
    atomicAdd(pending + 0, rgb.x);
    atomicAdd(pending + 1, rgb.y);
    atomicAdd(pending + 2, rgb.z);
  }
}

ccl_device_noinline void deep_bounded_write_atmosphere_rgb(
    KernelGlobals kg, const uint32_t source, const float anchor, const Spectrum contribution)
{
  if (!(anchor > 0.0f) || is_zero(contribution) ||
      deep_bounded_kind(source) == DeepBoundedSourceKind::EXCLUDED)
  {
    return;
  }
  const auto &b = deep_bounded_binding(kg);
  const uint32_t root = deep_bounded_slot(source);
  const float3 rgb = spectrum_to_rgb(contribution);
  if (root >= b.packet.root_capacity || !isfinite(rgb.x) || !isfinite(rgb.y) || !isfinite(rgb.z)) {
    deep_bounded_error(b.packet.status_ptr, DEEP_BOUNDED_NUMERIC);
    return;
  }

  const uint32_t count = deep_bounded_ptr<const uint32_t>(b.headers)[root] & DEEP_BOUNDED_COUNT_MASK;
  uint64_t fallback = UINT64_MAX;
  uint64_t target = UINT64_MAX;
  for (uint32_t i = 0; i < count; ++i) {
    const uint64_t index = root + uint64_t(i) * b.packet.root_capacity;
    if (deep_bounded_atmosphere_source(deep_bounded_load_object(b.raw, index),
                                      deep_bounded_load_shader(b.raw, index)))
    {
      const float z = deep_bounded_ptr<const float>(b.raw.z)[index];
      if (z == anchor) {
        target = index;
        break;
      }
      if (deep_bounded_ptr<const uint32_t>(b.raw.normal)[index] ==
          DEEP_BOUNDED_ATMOSPHERE_RAW_ANCHOR)
      {
        fallback = index;
      }
    }
  }
  if (target == UINT64_MAX) {
    target = fallback;
  }
  if (target == UINT64_MAX) {
    deep_bounded_error(b.packet.status_ptr, DEEP_BOUNDED_NO_SOURCE);
    return;
  }
  auto &record = deep_bounded_ptr<DeepBoundedRGBA>(b.raw.rgba)[target];
  atomicAdd(&record.r, rgb.x);
  atomicAdd(&record.g, rgb.y);
  atomicAdd(&record.b, rgb.z);
}
#  endif

CCL_NAMESPACE_END

#endif
