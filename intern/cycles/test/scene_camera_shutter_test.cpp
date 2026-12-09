/* SPDX-FileCopyrightText: 2026 Blender Authors
 *
 * SPDX-License-Identifier: Apache-2.0 */

#include <algorithm>
#include <cmath>
#include <limits>

#include "testing/testing.h"

#include "device/device.h"
#include "scene/camera.h"
#include "scene/integrator.h"
#include "scene/scene.h"
#include "scene/tables.h"
#include "util/stats.h"

#include "kernel/camera/camera.h"

CCL_NAMESPACE_BEGIN

class CameraShutter : public testing::Test {
 protected:
  Stats stats;
  Profiler profiler;
  unique_ptr<Device> device;
  unique_ptr<Scene> scene;

  void SetUp() override
  {
    ColorSpaceManager::init_fallback_config();
    device = Device::create(DeviceInfo(), stats, profiler, true);
    scene = make_unique<Scene>(SceneParams(), device.get());
    scene->integrator->set_motion_blur(true);
    scene->camera->set_camera_type(CAMERA_ORTHOGRAPHIC);
  }

  void update()
  {
    ASSERT_TRUE(scene->camera->device_update(device.get(), &scene->dscene, scene.get()));
  }

  void curve(const std::initializer_list<float> values)
  {
    array<float> weights;
    weights.resize(values.size());
    std::copy(values.begin(), values.end(), weights.begin());
    scene->camera->set_shutter_curve(weights);
    update();
  }

  float sample(const float time, const int y = 0)
  {
    KernelGlobalsCPU base;
    base.data = scene->dscene.data;
    base.data.integrator.pixel_jitter = zero_float2();
    base.lookup_table.data = scene->dscene.lookup_table.data();
    base.lookup_table.width = scene->dscene.lookup_table.size();
    ThreadKernelGlobalsCPU kg(base, nullptr, profiler, 0);
    Ray ray = {};
    int cache_miss = 0;
    camera_sample(&kg, 0, y, make_float2(0.5f), time, make_float2(0.5f), &ray, cache_miss);
    return ray.time;
  }
};

TEST_F(CameraShutter, UniformHasNoTableAndPreservesTimeSupport)
{
  EXPECT_EQ(scene->camera->kernel_camera.shutter_table_offset, TABLE_OFFSET_INVALID);
  update();
  EXPECT_EQ(scene->dscene.data.cam.shutter_table_offset, TABLE_OFFSET_INVALID);
  EXPECT_TRUE(scene->lookup_tables->lookup_tables.empty());
  for (int i = 0; i <= 4096; ++i) {
    const float u = float(i) / 4096.0f;
    EXPECT_EQ(sample(u), u);
  }
  EXPECT_EQ(sample(std::nextafter(0.0f, 1.0f)), std::nextafter(0.0f, 1.0f));
  EXPECT_EQ(sample(std::nextafter(1.0f, 0.0f)), std::nextafter(1.0f, 0.0f));
}

TEST_F(CameraShutter, OnlyStrictlyPositiveFiniteConstantsUseUniform)
{
  for (const float value :
       {0.25f, std::numeric_limits<float>::min(), std::numeric_limits<float>::max()})
  {
    curve({value, value, value});
    EXPECT_EQ(scene->dscene.data.cam.shutter_table_offset, TABLE_OFFSET_INVALID);
  }
  curve({});
  EXPECT_EQ(scene->dscene.data.cam.shutter_table_offset, TABLE_OFFSET_INVALID);
  for (const float value : {0.0f,
                            -1.0f,
                            std::numeric_limits<float>::infinity(),
                            std::numeric_limits<float>::quiet_NaN()})
  {
    curve({value, value, value});
    EXPECT_GE(scene->dscene.data.cam.shutter_table_offset, 0);
  }
  curve({1.0f, std::nextafter(1.0f, 2.0f), 1.0f});
  EXPECT_GE(scene->dscene.data.cam.shutter_table_offset, 0);
}

TEST_F(CameraShutter, CurveAndMotionSwitchesDoNotReuseOldTable)
{
  curve({0.1f, 1.0f, 0.1f});
  EXPECT_GE(scene->dscene.data.cam.shutter_table_offset, 0);
  EXPECT_EQ(scene->lookup_tables->lookup_tables.size(), 1);
  curve({1.0f, 1.0f, 1.0f});
  EXPECT_TRUE(scene->lookup_tables->lookup_tables.empty());
  EXPECT_EQ(sample(0.0f), 0.0f);
  curve({0.1f, 0.4f, 1.0f});
  EXPECT_EQ(scene->lookup_tables->lookup_tables.size(), 1);
  scene->integrator->set_motion_blur(false);
  update();
  EXPECT_EQ(scene->dscene.data.cam.shutter_table_offset, TABLE_OFFSET_INVALID);
  EXPECT_TRUE(scene->lookup_tables->lookup_tables.empty());
  EXPECT_EQ(sample(0.0f), 0.5f);
  EXPECT_EQ(sample(1.0f), 0.5f);
  scene->integrator->set_motion_blur(true);
  update();
  EXPECT_GE(scene->dscene.data.cam.shutter_table_offset, 0);
  EXPECT_EQ(scene->lookup_tables->lookup_tables.size(), 1);
}

TEST_F(CameraShutter, UniformStillUsesNativeRollingShutter)
{
  scene->camera->set_rolling_shutter_type(Camera::ROLLING_SHUTTER_TOP);
  scene->camera->set_rolling_shutter_duration(0.0f);
  update();
  EXPECT_EQ(sample(0.0f, 0), 1.0f);
  EXPECT_EQ(sample(1.0f, 0), 1.0f);
  const int height = scene->dscene.data.cam.height;
  EXPECT_EQ(sample(0.0f, height / 2), 0.5f);
  scene->camera->set_rolling_shutter_duration(1.0f);
  update();
  EXPECT_EQ(sample(0.125f, height / 2), 0.125f);
  EXPECT_EQ(sample(0.875f, height / 2), 0.875f);
  scene->camera->set_rolling_shutter_duration(0.25f);
  update();
  EXPECT_EQ(sample(0.0f, height / 2), 0.375f);
  EXPECT_EQ(sample(1.0f, height / 2), 0.625f);
}

CCL_NAMESPACE_END
