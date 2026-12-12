/* SPDX-FileCopyrightText: 2011-2022 Blender Foundation
 *
 * SPDX-License-Identifier: Apache-2.0 */

#include "scene/light.h"

#include "DNA_light_types.h"

#include "BLI_memory_utils.hh"
#include "DEG_depsgraph_query.hh"
#include "DNA_world_types.h"
#include "blender/sync.h"
#include "blender/util.h"
#include "scene/object.h"

CCL_NAMESPACE_BEGIN

static float2 light_motion_dimensions(const blender::Light &light, const bool equal_axes)
{
  if (light.type == blender::LA_AREA) {
    return make_float2(light.area_size, equal_axes ? light.area_size : light.area_sizey);
  }
  return make_float2(light.radius, 0.0f);
}

void BlenderSync::sync_light_motion_init(BObjectInfo &b_ob_info, Object *object)
{
  if (!object->get_geometry()->is_light())
    return;
  Light *light = static_cast<Light *>(object->get_geometry());
  if (light->is_background_light())
    return;
  if (!object->light_motion)
    object->light_motion = make_unique<LightMotionInfo>();
  LightMotionInfo &info = *object->light_motion;
  const uint steps = scene->need_motion() == Scene::MOTION_BLUR && !light->is_portal_light() ?
                         uint(object->get_motion().size()) :
                         0;
  if (info.steps != steps)
    scene->light_manager->tag_update(scene, LightManager::LIGHT_MODIFIED);
  info.steps = steps;
  info.motion_sampled.reset();
  if (steps > 1)
    info.motion_sampled.set(steps / 2);
  if (steps < 2 || light->is_sun_light())
    return;

  const pair<Light *, uint> key{light, steps};
  if (light_motion_capture.find(key) != light_motion_capture.end())
    return;
  const blender::Light &b_light = *blender::id_cast<blender::Light *>(b_ob_info.object_data);
  LightMotionCapture &capture = light_motion_capture[key];
  /* Original Main IDs survive frame_set; evaluated IDs must never be cached here. */
  capture.original_id = blender::DEG_get_original_id(b_ob_info.object_data);
  capture.equal_axes = b_light.area_shape == blender::LA_AREA_SQUARE ||
                       b_light.area_shape == blender::LA_AREA_DISK;
  capture.keys.resize(steps);
  capture.captured.resize(steps, false);
  capture.keys[steps / 2] = light_motion_dimensions(b_light, capture.equal_axes);
  capture.captured[steps / 2] = true;
  const float2 center = capture.keys[steps / 2];
  if (PointLight *point = dynamic_cast<PointLight *>(light))
    point->set_radius(center.x);
  if (AreaLight *area = dynamic_cast<AreaLight *>(light)) {
    area->set_sizeu(center.x);
    area->set_sizev(center.y);
  }
  light->tag_update(scene);
}

void BlenderSync::sync_light_motion(blender::Depsgraph &b_depsgraph, const float relative_time)
{
  if (scene->need_motion() != Scene::MOTION_BLUR)
    return;
  for (auto &[key, capture] : light_motion_capture) {
    const uint steps = key.second;
    const int index = int((relative_time + 1.0f) * 0.5f * (steps - 1));
    if (index < 0 || index >= int(steps) ||
        2.0f * float(index) / float(steps - 1) - 1.0f != relative_time || capture.captured[index])
      continue;
    blender::ID *evaluated = blender::DEG_get_evaluated_id(&b_depsgraph, capture.original_id);
    if (!evaluated) {
      progress.set_error("Missing evaluated light data during motion synchronization");
      return;
    }
    const blender::Light &b_light = *blender::id_cast<blender::Light *>(evaluated);
    capture.keys[index] = light_motion_dimensions(b_light, capture.equal_axes);
    capture.captured[index] = true;
  }
}

void BlenderSync::finish_light_motion()
{
  namespace blenlib_detail = blender::blenlib_detail;
  BLI_SCOPED_DEFER([&] { light_motion_capture.clear(); });
  if (progress.get_cancel()) {
    return;
  }
  for (const auto &[key, capture] : light_motion_capture) {
    if (std::find(capture.captured.begin(), capture.captured.end(), false) !=
        capture.captured.end())
    {
      progress.set_error("Incomplete light motion samples");
      return;
    }
  }
  /* Group once; avoid an all-lights by all-groups scan. */
  map<Light *, map<uint, vector<float2>>> grouped;
  for (auto &[key, capture] : light_motion_capture) {
    grouped[key.first].emplace(key.second, std::move(capture.keys));
  }
  /* Publish complete grids together, including clearing stale Steps/disabled groups. */
  for (Geometry *geometry : scene->geometry) {
    if (!geometry->is_light())
      continue;
    Light *light = static_cast<Light *>(geometry);
    map<uint, vector<float2>> shapes;
    const auto found = grouped.find(light);
    if (found != grouped.end())
      shapes = std::move(found->second);
    if (shapes != light->motion_shapes) {
      light->motion_shapes = std::move(shapes);
      scene->light_manager->tag_update(scene, LightManager::LIGHT_MODIFIED);
    }
  }
}

void BlenderSync::sync_light(BObjectInfo &b_ob_info, Light *light)
{
  blender::Light &b_light = *blender::id_cast<blender::Light *>(b_ob_info.object_data);

  light->name = b_light.id.name + 2;

  if (PointLight *point_light = dynamic_cast<PointLight *>(light)) {
    point_light->set_radius(b_light.radius);
    point_light->set_is_sphere(!(b_light.mode & blender::LA_USE_SOFT_FALLOFF));
  }
  else if (AreaLight *area_light = dynamic_cast<AreaLight *>(light)) {
    area_light->set_sizeu(b_light.area_size);
    area_light->set_spread(b_light.area_spread);
    if (b_light.area_shape == blender::LA_AREA_SQUARE ||
        b_light.area_shape == blender::LA_AREA_DISK)
    {
      area_light->set_sizev(area_light->get_sizeu());
    }
    else {
      area_light->set_sizev(b_light.area_sizey);
    }
    area_light->set_ellipse(b_light.area_shape == blender::LA_AREA_DISK ||
                            b_light.area_shape == blender::LA_AREA_ELLIPSE);
  }
  else if (SunLight *sun_light = dynamic_cast<SunLight *>(light)) {
    sun_light->set_angle(b_light.sun_angle);
  }
  if (SpotLight *spot_light = dynamic_cast<SpotLight *>(light)) {
    spot_light->set_angle(b_light.spotsize);
    spot_light->set_smooth(b_light.spotblend);
  }

  blender::PointerRNA light_rna_ptr = RNA_id_pointer_create(&b_light.id);

  /* Color and strength. */
  float3 light_color = make_float3(b_light.r, b_light.g, b_light.b);
  if (b_light.mode & blender::LA_USE_TEMPERATURE) {
    float color[3];
    RNA_float_get_array(&light_rna_ptr, "temperature_color", color);
    light_color *= make_float3(color[0], color[1], color[2]);
  }

  const float3 strength = light_color * b_light.energy * exp2f(b_light.exposure);
  light->set_strength(strength);

  /* normalize */
  light->set_normalize(!(b_light.mode & blender::LA_UNNORMALIZED));

  /* shadow */
  blender::PointerRNA clight = RNA_pointer_get(&light_rna_ptr, "cycles");
  light->set_cast_shadow(b_light.mode & blender::LA_SHADOW);
  light->set_shadow_color(make_float3(
      b_light.shadow_color[0], b_light.shadow_color[1], b_light.shadow_color[2]));
  light->set_use_mis(get_boolean(clight, "use_multiple_importance_sampling"));

  /* caustics light */
  light->set_use_caustics(get_boolean(clight, "is_caustics_light"));

  light->set_max_bounces(get_int(clight, "max_bounces"));

  if (AreaLight *area_light = dynamic_cast<AreaLight *>(light)) {
    area_light->set_is_portal(get_boolean(clight, "is_portal"));
  }

  /* tag */
  light->tag_update(scene);
}

void BlenderSync::sync_background_light(blender::bScreen *b_screen, blender::View3D *b_v3d)
{
  blender::World *b_world = view_layer.world_override ? view_layer.world_override : b_scene->world;

  if (b_world) {
    blender::PointerRNA world_rna_ptr = RNA_id_pointer_create(&b_world->id);
    blender::PointerRNA cworld = RNA_pointer_get(&world_rna_ptr, "cycles");

    enum SamplingMethod { SAMPLING_NONE = 0, SAMPLING_AUTOMATIC, SAMPLING_MANUAL, SAMPLING_NUM };
    const int sampling_method = get_enum(
        cworld, "sampling_method", SAMPLING_NUM, SAMPLING_AUTOMATIC);
    const bool sample_as_light = (sampling_method != SAMPLING_NONE);

    /* Create object. */
    Object *object;
    const ObjectKey object_key(b_world, nullptr, b_world, false);
    bool update = object_map.add_or_update(&object, &b_world->id, &b_world->id, object_key);
    if (update) {
      /* Lights should be shadow catchers by default. */
      object->set_is_shadow_catcher(true);
    }

    object->set_lightgroup(
        ustring((b_world && b_world->lightgroup) ? b_world->lightgroup->name : ""));
    object->set_asset_name(ustring(b_world->id.name + 2));

    /* Create geometry. */
    const GeometryKey geom_key{b_world, Geometry::BACKGROUND_LIGHT};
    Geometry *geom = geometry_map.find(geom_key);
    if (geom) {
      update |= geometry_map.update(geom, &b_world->id);
    }
    else {
      geom = scene->create_light_node<BackgroundLight>();
      geometry_map.add(geom_key, geom);
      object->set_geometry(geom);
      update = true;
    }

    if (update || world_recalc || b_world != world_map) {
      /* Initialize light geometry. */
      BackgroundLight *light = static_cast<BackgroundLight *>(geom);

      array<Node *> used_shaders;
      used_shaders.push_back_slow(scene->default_background);
      light->set_used_shaders(used_shaders);

      if (sampling_method == SAMPLING_MANUAL) {
        light->set_map_resolution(get_int(cworld, "sample_map_resolution"));
      }
      else {
        light->set_map_resolution(0);
      }

      light->set_use_mis(sample_as_light);
      light->set_shadow_color(get_float3(cworld, "shadow_color"));
      light->set_max_bounces(get_int(cworld, "max_bounces"));

      /* Caustic light. */
      light->set_use_caustics(get_boolean(cworld, "is_caustics_light"));

      light->set_cast_shadow(get_boolean(cworld, "use_shadows"));

      light->tag_update(scene);

      geometry_map.set_recalc(b_world);
    }
  }

  world_map = b_world;
  world_recalc = false;
  viewport_parameters = BlenderViewportParameters(b_screen, b_v3d, use_developer_ui);
}

CCL_NAMESPACE_END
