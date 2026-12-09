/* SPDX-FileCopyrightText: 2026 Blender Authors
 * SPDX-License-Identifier: Apache-2.0 */

#include <gtest/gtest.h>

#include "kernel/integrator/atmosphere_volume_light.h"
#include "kernel/light/point.h"
#include "kernel/light/tree.h"

#include "device/device.h"
#include "scene/atmosphere_light_bounds.h"
#include "scene/camera.h"
#include "scene/integrator.h"
#include "scene/light_tree.h"
#include "scene/object.h"
#include "util/progress.h"
#include "util/stats.h"

CCL_NAMESPACE_BEGIN

TEST(LightMotionAtmosphere, CurrentRadiusAndAreaAdmission)
{
  KernelGlobalsCPU base;
  Profiler profiler;
  KernelLight lights[1] = {};
  KernelObject objects[1] = {};
  float shapes[] = {0.1f, 0.3f, 0.7f, 1, 1, 0, 0, 2, 2};
  objects[0].tfm = transform_translate(2, 1, 3);
  objects[0].itfm = transform_inverse(objects[0].tfm);
  lights[0].type = LIGHT_POINT;
  lights[0].object_id = 0;
  lights[0].co = make_float3(2, 1, 3);
  lights[0].spot = light_point_parameters(0.3f, true, true);
  lights[0].motion_descriptor = 3 | LIGHT_MOTION_SHAPE | LIGHT_MOTION_NORMALIZE |
                                LIGHT_MOTION_SPHERE;
  base.lights = {lights, 1};
  base.objects = {objects, 1};
  base.light_motion = {shapes, 9};
  ThreadKernelGlobalsCPU kg(base, nullptr, profiler, 0);
  AtmosphereLocalLightRecord record;
  for (const float time : {0.0f, 0.5f, 1.0f}) {
    ASSERT_TRUE(atmosphere_volume_build_local_light_record(
        &kg, 0, zero_float3(), make_float3(0, 0, 1), 10, time, OBJECT_NONE, 0, &record));
    EXPECT_EQ(record.equiangular_center, make_float3(2, 1, 3));
    EXPECT_NEAR(record.equiangular_distance_floor, shapes[int(time * 2)], 1e-7f);
  }
  lights[0].type = LIGHT_AREA;
  lights[0].motion_offset = 3;
  lights[0].motion_descriptor = 3 | LIGHT_MOTION_SHAPE | LIGHT_MOTION_NORMALIZE;
  lights[0].area = light_area_geometry(&objects[0].tfm, zero_float2(), false, true);
  EXPECT_FALSE(atmosphere_volume_build_local_light_record(
      &kg, 0, zero_float3(), make_float3(0, 0, 1), 10, 0.5f, OBJECT_NONE, 0, &record));
}

TEST(LightMotionAtmosphere, DynamicLightsKeepUnboundedFogSupport)
{
  KernelLight light = {};
  light.type = LIGHT_SPOT;
  light.spot = light_point_parameters(0.3f, true, false);
  light.spot.cos_half_spot_angle = cosf(0.2f);
  light.spot.half_cot_half_spot_angle = 0.5f / tanf(0.2f);
  const Transform tfm = transform_identity();
  light_spot_geometry(&light.spot, &tfm);
  ASSERT_NE(atmosphere_light_bounds(light, tfm).axis, 0);
  for (int flag : {LIGHT_MOTION_TRANSFORM, LIGHT_MOTION_SHAPE, LIGHT_MOTION_SUN}) {
    light.motion_descriptor = flag | 3;
    EXPECT_EQ(atmosphere_light_bounds(light, tfm).axis, 0);
  }
  light.motion_descriptor = 0;
  EXPECT_NE(atmosphere_light_bounds(light, tfm).axis, 0);
}

TEST(LightMotionAtmosphere, DiskConeContainsTransformedSpotBoundary)
{
  for (float shear : {0.0f, 0.3f, -0.5f}) {
    Transform tfm = transform_rotate(0.7f, make_float3(1, 2, 3)) * transform_scale(2, 3, 4);
    tfm.x.z += shear;
    KernelSpotLight spot = light_point_parameters(0.3f, true, false);
    spot.cos_half_spot_angle = cosf(0.2f);
    spot.half_cot_half_spot_angle = 0.5f / tanf(0.2f);
    light_spot_geometry(&spot, &tfm);
    light_spot_atmosphere_geometry(&spot, &tfm);
    ASSERT_GT(spot.atmosphere_disk_cone_cos, 0);
    for (int i = 0; i < 128; ++i) {
      const float phi = M_2PI_F * i / 128;
      const float3 ray = make_float3(sinf(0.2f) * cosf(phi), sinf(0.2f) * sinf(phi), -cosf(0.2f));
      const float3 direction = normalize(transform_direction(&tfm, ray));
      EXPECT_GE(dot(direction, make_float3(spot.dir)), spot.atmosphere_disk_cone_cos);
    }
  }
}

TEST(LightMotionGeometry, NativePointRadiusAndPower)
{
  const KernelSpotLight point = light_point_parameters(2.0f, true, true);
  EXPECT_EQ(point.radius, 2.0f);
  EXPECT_TRUE(point.is_sphere);
  EXPECT_NEAR(point.eval_fac, M_1_PI_F / (16 * M_PI_F), 1e-8f);
  const KernelSpotLight delta = light_point_parameters(0.0f, true, true);
  EXPECT_FALSE(delta.is_sphere);
  EXPECT_EQ(delta.eval_fac, 0.25f * M_1_PI_F);
  EXPECT_EQ(light_point_parameters(0.0f, false, true).eval_fac, M_1_PI_F);
}

TEST(LightMotionGeometry, NativeAreaScaleAndEllipse)
{
  const Transform tfm = transform_rotate(0.3f, make_float3(1, 2, 3)) * transform_scale(2, 4, 1);
  for (bool ellipse : {false, true}) {
    const KernelAreaLight area = light_area_geometry(&tfm, make_float2(2, 3), ellipse, true);
    EXPECT_TRUE(light_area_is_valid(&area));
    EXPECT_NEAR(area.len_u, 4, 1e-6f);
    EXPECT_NEAR(area.len_v, 12, 2e-6f);
    const float expected = 1.0f / (48.0f * (ellipse ? M_PI_4_F : 1.0f));
    EXPECT_NEAR(fabsf(area.invarea), expected, 1e-7f);
    EXPECT_EQ(area.invarea < 0, ellipse);
  }
}

TEST(LightMotionGeometry, ZeroAreaHasNoContribution)
{
  for (int axis = 0; axis < 3; ++axis) {
    float3 scale = one_float3();
    scale[axis] = 0;
    const Transform tfm = transform_scale(scale);
    const KernelAreaLight area = light_area_geometry(&tfm, make_float2(2, 3), false, true);
    EXPECT_FALSE(light_area_is_valid(&area));
    EXPECT_TRUE(isfinite_safe(area.invarea));
    EXPECT_TRUE(isfinite_safe(make_float3(area.axis_u)));
    EXPECT_TRUE(isfinite_safe(make_float3(area.axis_v)));
  }
}

TEST(LightMotionGeometry, SpotScaleKeepsSphereRadius)
{
  KernelSpotLight spot = light_point_parameters(0.3f, true, true);
  spot.half_cot_half_spot_angle = 0.5f / tanf(M_PI_F / 8);
  const Transform tfm = transform_scale(2, 3, 4);
  light_spot_geometry(&spot, &tfm);
  EXPECT_EQ(spot.radius, 0.3f);
  EXPECT_NEAR(
      spot.cos_half_larger_spread, 1.0f / sqrtf(1 + sqr(tanf(M_PI_F / 8)) * 9 / 16), 1e-6f);
}

TEST(LightMotionGeometry, DegenerateSpotSegmentIsFinite)
{
  for (const float radius : {0.0f, 0.5f}) {
    for (const float3 scale :
         {make_float3(0, 1, 1), make_float3(1, 0, 1), make_float3(1, 1, 0), zero_float3()})
    {
      KernelSpotLight spot = light_point_parameters(radius, true, true);
      spot.half_cot_half_spot_angle = 1;
      const Transform tfm = transform_scale(scale);
      light_spot_geometry(&spot, &tfm);
      EXPECT_TRUE(isfinite_safe(spot.ray_segment_dp));
      EXPECT_TRUE(isfinite_safe(spot.cos_half_larger_spread));
      EXPECT_TRUE(isfinite_safe(make_float3(spot.dir)));
      if (scale.x == 0 || scale.y == 0) {
        EXPECT_EQ(spot.ray_segment_dp, FLT_MAX);
      }
      else if (radius == 0) {
        EXPECT_EQ(spot.ray_segment_dp, 0);
      }
    }
  }
}

TEST(LightMotionGeometry, HemisphereSpotBoundaryKeepsSpread)
{
  KernelSpotLight spot = light_point_parameters(1, true, true);
  spot.half_cot_half_spot_angle = 0.5f / tanf(M_PI_2_F);
  const Transform tfm = transform_identity();
  light_spot_geometry(&spot, &tfm);
  EXPECT_NEAR(spot.cos_half_larger_spread, 0.0f, 1e-6f);
}

TEST(LightMotionGeometry, SphereCenterSampleIsFinite)
{
  LightParams params = {};
  params.spot = light_point_parameters(0.5f, true, true);
  params.valid = true;
  LightSample sample = {};
  ASSERT_TRUE(point_light_sample(
      &params, make_float2(0.25f, 0.75f), zero_float3(), make_float3(0, 0, 1), 0, &sample));
  EXPECT_TRUE(isfinite_safe(sample.pdf));
  EXPECT_TRUE(isfinite_safe(sample.P));
  EXPECT_NEAR(len(sample.P), 0.5f, 1e-6f);
}

TEST(LightMotionTree, SampleAndReversePdfUseTheSameTime)
{
  KernelGlobalsCPU base;
  Profiler profiler;
  KernelLight lights[3] = {};
  KernelObject objects[3] = {};
  KernelLightTreeEmitter emitters[3] = {};
  KernelLightTreeNode nodes[3] = {};
  float shapes[] = {1, 0, 1, 1, 1, 0, 0, 1, 1};
  for (int i = 0; i < 3; ++i) {
    lights[i].type = LIGHT_POINT;
    lights[i].co = make_float3(float(i - 1), 0, 3);
    lights[i].spot = light_point_parameters(0.25f, false, true);
    lights[i].object_id = i;
    emitters[i].light.id = ~i;
    emitters[i].energy = 1;
    emitters[i].theta_o = M_PI_F;
    emitters[i].theta_e = M_PI_2_F;
    emitters[i].bit_trail = i == 2 ? 1 : 0;
    objects[i].tfm = transform_translate(lights[i].co);
    objects[i].itfm = transform_inverse(objects[i].tfm);
  }
  lights[0].motion_descriptor = 3 | LIGHT_MOTION_SHAPE | LIGHT_MOTION_SPHERE;
  lights[0].motion_offset = 0;
  lights[0].spot.tree_energy = 1;
  lights[1].type = LIGHT_AREA;
  lights[1].area = light_area_geometry(&objects[1].tfm, zero_float2(), false, false);
  lights[1].area.tree_energy = 1;
  lights[1].motion_descriptor = 3 | LIGHT_MOTION_SHAPE;
  lights[1].motion_offset = 3;
  emitters[1].theta_e = M_PI_2_F;
  for (KernelLightTreeNode &node : nodes) {
    node.bbox.min = make_float3(-3, -3, 1);
    node.bbox.max = make_float3(3, 3, 5);
    node.bcone.axis = make_float3(0, 0, -1);
    node.bcone.theta_o = M_PI_F;
    node.bcone.theta_e = M_PI_2_F;
    node.energy = 20;
    node.flags = LIGHT_TREE_HAS_MOTION;
  }
  nodes[0].type = LIGHT_TREE_INNER;
  nodes[0].num_emitters = -1;
  nodes[0].inner.left_child = 1;
  nodes[0].inner.right_child = 2;
  nodes[1].type = nodes[2].type = LIGHT_TREE_LEAF;
  nodes[1].num_emitters = 2;
  nodes[1].leaf.first_emitter = 0;
  nodes[2].num_emitters = 1;
  nodes[2].leaf.first_emitter = 2;
  nodes[2].flags = 0;
  base.lights = {lights, 3};
  base.objects = {objects, 3};
  base.light_motion = {shapes, 9};
  base.light_tree_nodes = {nodes, 3};
  base.light_tree_emitters = {emitters, 3};
  base.data.integrator.use_direct_light = true;
  ThreadKernelGlobalsCPU kg(base, nullptr, profiler, 0);
  const float3 P = zero_float3(), N = make_float3(0, 0, 1);
  for (bool linked : {false, true}) {
    kg.data.kernel_features = linked ? KERNEL_FEATURE_LIGHT_LINKING : 0;
    kg.data.integrator.light_flags = KERNEL_INTEGRATOR_LIGHT_MOTION;
    kg.data.light_link_sets[1].light_tree_root = 1;
    objects[0].receiver_light_set = 1;
    const int receiver = linked ? 0 : OBJECT_NONE;
    for (float time : {0.0f, 0.125f, 0.5f, 0.875f, 1.0f}) {
      float sum = 0;
      for (int i = 0; i < 3; ++i) {
        const float pdf = light_tree_pdf<false>(&kg, P, N, 0, time, 0, 0, i, receiver);
        EXPECT_TRUE(isfinite_safe(pdf));
        sum += pdf;
        if (time == 0.5f && i == 1)
          EXPECT_EQ(pdf, 0); /* Transmission must not resurrect a zero-area light. */
        else if (i == 1)
          EXPECT_GT(pdf, 0);
      }
      EXPECT_NEAR(sum, 1, 2e-6f);
      for (int i = 0; i < 64; ++i) {
        LightSample sample = {};
        ASSERT_TRUE(
            light_tree_sample<false>(&kg, (i + 0.5f) / 64, P, N, 0, time, receiver, 0, &sample));
        EXPECT_NEAR(sample.pdf_selection,
                    light_tree_pdf<false>(&kg, P, N, 0, time, 0, 0, sample.emitter_id, receiver),
                    2e-6f);
        ASSERT_TRUE(light_tree_sample<true>(
            &kg, (i + 0.5f) / 64, P, N, 6, time, receiver, SD_BSDF_HAS_TRANSMISSION, &sample));
        EXPECT_NEAR(
            sample.pdf_selection,
            light_tree_pdf<true>(
                &kg, P, N, 6, time, PATH_RAY_MIS_HAD_TRANSMISSION, 0, sample.emitter_id, receiver),
            2e-6f);
      }
    }
  }
  kg.data.integrator.light_flags = 0;
  for (int i = 0; i < 3; ++i)
    EXPECT_EQ(light_tree_pdf<false>(&kg, P, N, 0, 0.0f, 0, 0, i, 0),
              light_tree_pdf<false>(&kg, P, N, 0, 1.0f, 0, 0, i, 0));
  kg.data.integrator.light_flags = KERNEL_INTEGRATOR_LIGHT_MOTION;
  lights[2].co = zero_float3();
  float maximum, minimum;
  light_tree_emitter_importance<true>(&kg, P, N, 6, 0.5f, true, 2, maximum, minimum);
  EXPECT_TRUE(isfinite_safe(maximum));
  EXPECT_GT(maximum, 0);
}

TEST(LightMotionTree, CenterAndCollinearVolumeWeightsAreFinite)
{
  for (float3 center : {zero_float3(), make_float3(0, 0, 1), make_float3(0, 0, -1)}) {
    const float3 v = compute_v(
        center, zero_float3(), make_float3(0, 0, 1), make_float3(1, 0, 0), 2);
    EXPECT_TRUE(isfinite_safe(v));
  }
  KernelLightTreeNode node = {};
  node.bcone.axis = make_float3(0, 0, 1);
  node.bcone.theta_o = M_PI_F;
  node.bcone.theta_e = M_PI_2_F;
  node.energy = 1;
  node.flags = LIGHT_TREE_HAS_MOTION;
  float maximum, minimum;
  light_tree_node_importance<false>(
      zero_float3(), make_float3(0, 0, 1), 0, true, &node, maximum, minimum);
  EXPECT_TRUE(isfinite_safe(maximum));
  EXPECT_GT(maximum, 0);
  EXPECT_EQ(minimum, 0);
  light_tree_node_importance<true>(
      zero_float3(), make_float3(0, 0, 1), 2, true, &node, maximum, minimum);
  EXPECT_TRUE(isfinite_safe(maximum));
  EXPECT_GT(maximum, 0);
  light_tree_importance<false>(make_float3(0, 0, 1),
                               false,
                               make_float3(0, 0, 1),
                               1,
                               node.bcone,
                               2,
                               2,
                               3,
                               1,
                               maximum,
                               minimum);
  EXPECT_FLOAT_EQ(maximum, 0.75f);
  EXPECT_EQ(minimum, 0);
  light_tree_importance<true>(make_float3(0, 0, 1),
                              true,
                              make_float3(0, 0, 1),
                              1,
                              node.bcone,
                              2,
                              2,
                              3,
                              0.4f,
                              maximum,
                              minimum);
  EXPECT_FLOAT_EQ(maximum, 0.6f);
  EXPECT_EQ(minimum, 0);
}

TEST(LightMotionTree, BoundContainsPivotArcAndSizeScaleInteriorPeak)
{
  ColorSpaceManager::init_fallback_config();
  Stats stats;
  Profiler profiler;
  unique_ptr<Device> device(Device::create(DeviceInfo(), stats, profiler, true));
  Scene scene(SceneParams(), device.get());
  AreaLight *light = scene.create_node<AreaLight>();
  light->set_strength(one_float3());
  light->set_normalize(false);
  Object *object = scene.create_node<Object>();
  object->index = 0;
  object->set_geometry(light);
  object->set_motion_pivot(make_float3(2, 0, 0));
  array<Transform> motion;
  motion.resize(3);
  for (int i = 0; i < 3; ++i)
    motion[i] = transform_rotate(i * M_PI_2_F, make_float3(0, 1, 0)) *
                transform_scale(float(i), 3.0f - i, 1.0f);
  object->set_tfm(motion[1]);
  object->set_motion(motion);
  object->light_motion = make_unique<LightMotionInfo>();
  object->light_motion->steps = 3;
  object->light_motion->dynamic = true;
  object->light_motion->descriptor = LIGHT_MOTION_TRANSFORM | LIGHT_MOTION_SHAPE;
  light->motion_shapes[3] = {make_float2(3, 0), make_float2(0, 3), make_float2(3, 0)};
  LightTreeEmitter emitter(&scene, ~0, object->index);
  ASSERT_GT(emitter.measure.energy, 0);
  EXPECT_TRUE(emitter.measure.has_motion);
  DecomposedTransform keys[3];
  ASSERT_TRUE(transform_motion_decompose(
      keys, object->get_motion().data(), 3, object->get_motion_pivot()));
  for (bool linear : {false, true}) {
    for (int i = 0; i <= 256; ++i) {
      const float time = i / 256.0f;
      const int segment = std::min(int(time * 2), 1);
      const float2 size = interp(light->motion_shapes[3][segment],
                                 light->motion_shapes[3][segment + 1],
                                 time * 2 - segment);
      Transform tfm;
      transform_motion_array_interpolate(&tfm, keys, 3, time, linear);
      const float area = len(transform_get_column(&tfm, 0) * size.x) *
                         len(transform_get_column(&tfm, 1) * size.y);
      EXPECT_LE(light->light_tree_base_energy() * area, emitter.measure.energy * 1.00001f);
      for (float u : {-0.5f, 0.5f})
        for (float v : {-0.5f, 0.5f}) {
          const float3 p = transform_point(&tfm, make_float3(u * size.x, v * size.y, 0));
          for (int axis = 0; axis < 3; ++axis) {
            EXPECT_GE(p[axis], emitter.measure.bbox.min[axis]);
            EXPECT_LE(p[axis], emitter.measure.bbox.max[axis]);
          }
        }
    }
  }
  /* Device fast-math can flush the squared radius while Host gradual underflow
   * still retains a nonzero area. Both native branches must fit the envelope. */
  PointLight *point = scene.create_node<PointLight>();
  point->set_strength(one_float3());
  point->set_normalize(false);
  point->motion_shapes[3] = {
      make_float2(1e-20f, 0), make_float2(2e-20f, 0), make_float2(3e-20f, 0)};
  object->set_geometry(point);
  object->light_motion->descriptor = LIGHT_MOTION_SHAPE;
  const LightTreeEmitter tiny(&scene, ~0, object->index);
  EXPECT_GE(tiny.measure.energy, 4.0f * point->light_tree_base_energy());
}

TEST(LightMotionLifecycle, CapturedZeroTransformsSurviveCleanup)
{
  RecordProperty("light_motion_info_bytes", sizeof(LightMotionInfo));
  for (const int zero_key : {0, 2}) {
    for (const bool hide_missing : {false, true}) {
      AreaLight light;
      Object object;
      object.set_geometry(&light);
      object.set_tfm(transform_scale(0.5f, 0.5f, 0.5f));
      object.set_hide_on_missing_motion(hide_missing);
      array<Transform> motion(3);
      motion[0] = transform_scale(1, 1, 1);
      motion[1] = object.get_tfm();
      motion[2] = transform_scale(2, 2, 2);
      motion[zero_key] = transform_empty();
      object.set_motion(motion);
      object.light_motion = make_unique<LightMotionInfo>();
      object.light_motion->steps = 3;
      object.light_motion->motion_sampled.set();

      /* Both the offset preparation and per-object update perform this cleanup. */
      for (int pass = 0; pass < 2; ++pass) {
        object.update_motion(Scene::MOTION_BLUR);
        ASSERT_EQ(object.get_motion().size(), 3);
        EXPECT_EQ(object.get_motion()[zero_key], transform_empty());
        EXPECT_EQ(object.get_tfm(), transform_scale(0.5f, 0.5f, 0.5f));
      }
    }
  }
}

TEST(LightMotionLifecycle, MissingTransformsKeepNativePolicy)
{
  AreaLight light;
  Object object;
  object.set_geometry(&light);
  object.set_tfm(transform_scale(0.5f, 0.5f, 0.5f));
  object.light_motion = make_unique<LightMotionInfo>();
  object.light_motion->steps = 3;
  object.light_motion->motion_sampled.set(0);
  object.light_motion->motion_sampled.set(1);
  array<Transform> motion(3);
  motion[0] = transform_scale(1, 1, 1);
  motion[1] = object.get_tfm();
  motion[2] = transform_empty();
  object.set_motion(motion);
  object.update_motion(Scene::MOTION_BLUR);
  EXPECT_EQ(object.get_motion().size(), 2);

  object.set_hide_on_missing_motion(true);
  motion.resize(3);
  motion[0] = transform_scale(1, 1, 1);
  motion[1] = object.get_tfm();
  motion[2] = transform_empty();
  object.set_motion(motion);
  object.update_motion(Scene::MOTION_BLUR);
  EXPECT_TRUE(object.get_motion().empty());
  EXPECT_EQ(object.get_tfm(), transform_empty());

  /* Vector passes retain native sentinel behavior even with a captured-light mask. */
  object.set_hide_on_missing_motion(false);
  object.set_tfm(transform_scale(0.5f, 0.5f, 0.5f));
  object.light_motion->motion_sampled.set();
  motion.resize(3);
  motion[0] = transform_empty();
  motion[1] = object.get_tfm();
  motion[2] = transform_scale(1, 1, 1);
  object.set_motion(motion);
  object.update_motion(Scene::MOTION_PASS);
  ASSERT_EQ(object.get_motion().size(), 3);
  EXPECT_EQ(object.get_motion()[0], object.get_tfm());
}

TEST(LightMotionLifecycle, CancellationKeepsPreviousTablesAndPendingUpdate)
{
  ColorSpaceManager::init_fallback_config();
  Stats stats;
  Profiler profiler;
  unique_ptr<Device> device(Device::create(DeviceInfo(), stats, profiler, true));
  Scene scene(SceneParams(), device.get());
  scene.integrator->set_motion_blur(true);
  scene.camera->set_shuttertime(0.5f);
  Object *objects[2];
  for (Object *&object : objects) {
    PointLight *light = scene.create_node<PointLight>();
    light->motion_shapes[3] = {make_float2(0.1f, 0), make_float2(0.2f, 0), make_float2(0.3f, 0)};
    object = scene.create_node<Object>();
    object->set_geometry(light);
    object->light_motion = make_unique<LightMotionInfo>();
    object->light_motion->steps = 3;
  }

  /* These are pre-existing tables; cancellation must not free/reallocate them. */
  KernelLight *previous = scene.dscene.lights.alloc(1);
  previous[0] = {};
  previous[0].type = LIGHT_SUN;
  float *previous_motion = scene.dscene.light_motion.alloc(1);
  previous_motion[0] = 123.0f;
  scene.dscene.data.integrator.num_lights = 7;
  Progress progress;
  progress.set_cancel("before preparation");
  scene.light_manager->device_update(device.get(), &scene.dscene, &scene, progress);
  EXPECT_FALSE(objects[0]->light_motion->prepared);
  EXPECT_TRUE(scene.light_manager->need_update());
  EXPECT_EQ(scene.dscene.lights.data(), previous);
  EXPECT_EQ(scene.dscene.light_motion.data(), previous_motion);

  progress.reset();
  progress.set_cancel_callback([&]() {
    if (objects[0]->light_motion->prepared)
      progress.set_cancel("during preparation");
  });
  scene.light_manager->device_update(device.get(), &scene.dscene, &scene, progress);
  EXPECT_TRUE(progress.get_cancel());
  EXPECT_FALSE(progress.get_error());
  EXPECT_TRUE(objects[0]->light_motion->prepared);
  EXPECT_FALSE(objects[1]->light_motion->prepared);
  EXPECT_TRUE(scene.light_manager->need_update());
  ASSERT_EQ(scene.dscene.lights.size(), 1);
  EXPECT_EQ(scene.dscene.lights.data(), previous);
  EXPECT_EQ(scene.dscene.lights.data()[0].type, LIGHT_SUN);
  ASSERT_EQ(scene.dscene.light_motion.size(), 1);
  EXPECT_EQ(scene.dscene.light_motion.data(), previous_motion);
  EXPECT_EQ(scene.dscene.light_motion.data()[0], 123.0f);
  EXPECT_EQ(scene.dscene.data.integrator.num_lights, 7);
}

TEST(LightMotionLifecycle, MismatchedGridsFailBeforeUpload)
{
  class MotionManager : public LightManager {
   public:
    using LightManager::prepare_motion;
  };
  ColorSpaceManager::init_fallback_config();
  Stats stats;
  Profiler profiler;
  unique_ptr<Device> device(Device::create(DeviceInfo(), stats, profiler, true));
  for (const LightType type : {LIGHT_POINT, LIGHT_SPOT, LIGHT_AREA}) {
    Scene scene(SceneParams(), device.get());
    scene.integrator->set_motion_blur(true);
    scene.integrator->set_use_light_tree(true);
    scene.camera->set_shuttertime(0.5f);
    Light *light = type == LIGHT_POINT ? static_cast<Light *>(scene.create_node<PointLight>()) :
                   type == LIGHT_SPOT  ? static_cast<Light *>(scene.create_node<SpotLight>()) :
                                         static_cast<Light *>(scene.create_node<AreaLight>());
    light->motion_shapes[3] = {
        make_float2(0.1f, 0.1f), make_float2(0.2f, 0.2f), make_float2(0.3f, 0.3f)};
    Object *object = scene.create_node<Object>();
    object->index = 0;
    object->set_geometry(light);
    object->set_tfm(transform_identity());
    object->light_motion = make_unique<LightMotionInfo>();
    object->light_motion->steps = 3;
    object->light_motion->motion_sampled.set(0);
    object->light_motion->motion_sampled.set(1);
    array<Transform> motion(3);
    motion[0] = transform_translate(-1, 0, 0);
    motion[1] = object->get_tfm();
    motion[2] = transform_empty();
    object->set_motion(motion);
    object->update_motion(Scene::MOTION_BLUR);
    ASSERT_EQ(object->get_motion().size(), 2);

    MotionManager manager;
    Progress progress;
    vector<float> data;
    const bool valid = manager.prepare_motion(&scene, progress, data);
    EXPECT_FALSE(valid);
    /* Stop before any unsafe tree access when this test runs on the old implementation. */
    if (valid)
      continue;
    EXPECT_TRUE(progress.get_error());
    EXPECT_EQ(progress.get_error_message(), "Mismatched light motion grids");
    EXPECT_TRUE(data.empty());

    KernelLight *previous = scene.dscene.lights.alloc(1);
    previous[0] = {};
    previous[0].type = LIGHT_SUN;
    float *previous_motion = scene.dscene.light_motion.alloc(1);
    previous_motion[0] = 123;
    scene.dscene.data.integrator.num_lights = 7;
    progress.reset();
    manager.device_update(device.get(), &scene.dscene, &scene, progress);
    EXPECT_TRUE(progress.get_error());
    EXPECT_EQ(progress.get_error_message(), "Mismatched light motion grids");
    EXPECT_EQ(scene.dscene.lights.data(), previous);
    EXPECT_EQ(scene.dscene.light_motion.data(), previous_motion);
    EXPECT_EQ(scene.dscene.lights.data()[0].type, LIGHT_SUN);
    EXPECT_EQ(scene.dscene.light_motion.data()[0], 123);
    EXPECT_EQ(scene.dscene.data.integrator.num_lights, 7);
    EXPECT_TRUE(manager.need_update());
  }
}

CCL_NAMESPACE_END
