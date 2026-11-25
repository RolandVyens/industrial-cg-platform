/* SPDX-FileCopyrightText: 2011-2022 Blender Foundation
 *
 * SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include "graph/node.h"

#include "util/types.h"

CCL_NAMESPACE_BEGIN

class Device;
class DeviceScene;
class Scene;
class Shader;

class Background : public Node {
 public:
  NODE_DECLARE

  NODE_SOCKET_API(bool, use_shader)

  NODE_SOCKET_API(uint, visibility)
  NODE_SOCKET_API(Shader *, shader)

  NODE_SOCKET_API(bool, transparent)
  NODE_SOCKET_API(bool, transparent_glass)
  NODE_SOCKET_API(float, transparent_roughness_threshold)

  NODE_SOCKET_API(ustring, lightgroup)

  NODE_SOCKET_API(bool, atmosphere_enabled)
  NODE_SOCKET_API(float3, atmosphere_color)
  NODE_SOCKET_API(float, atmosphere_density)
  NODE_SOCKET_API(float3, atmosphere_attenuation_color)
  NODE_SOCKET_API(float, atmosphere_attenuation)
  NODE_SOCKET_API(float, atmosphere_anisotropy)
  NODE_SOCKET_API(int, atmosphere_samples_per_light)
  NODE_SOCKET_API(float, atmosphere_camera_visibility)
  NODE_SOCKET_API(Shader *, atmosphere_density_program)
  NODE_SOCKET_API(Shader *, atmosphere_color_program)

  Background();
  ~Background() override;

  void device_update(Device *device, DeviceScene *dscene, Scene *scene);
  void device_free(Device *device, DeviceScene *dscene);

  void tag_update(Scene *scene);

  Shader *get_shader(const Scene *scene);
};

CCL_NAMESPACE_END
