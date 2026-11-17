/* SPDX-FileCopyrightText: 2011-2022 Blender Foundation
 *
 * SPDX-License-Identifier: Apache-2.0 */

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "BKE_image_format.hh"
#include "BKE_main.hh"
#include "BKE_blender_project.hh"
#include "BKE_path_templates.hh"
#include "BKE_report.hh"
#include "BKE_scene.hh"
#include "BLI_listbase.hh"
#include "DNA_layer_types.h"
#include "DEG_depsgraph_query.hh"
#include "DNA_screen_types.h"
#include "DNA_space_types.h"
#include "RNA_prototypes.hh"

#include "device/device.h"

#include "scene/background.h"
#include "scene/bake.h"
#include "scene/camera.h"
#include "scene/film.h"
#include "scene/integrator.h"
#include "scene/light.h"
#include "scene/mesh.h"
#include "scene/object.h"
#include "scene/scene.h"
#include "scene/shader.h"
#include "scene/stats.h"

#include "session/buffers.h"
#include "session/deep_buffers.h"
#include "session/deep_frame_pipeline.h"
#include "session/session.h"

#include "IMB_imbuf.hh"
#include "IMB_imbuf_types.hh"
#include "IMB_openexr.hh"
#include "RE_deep_data.hh"
#include "RE_deep_output.hh"
#include "RE_pipeline.h"

#include "util/hash.h"
#include "util/log.h"
#include "util/murmurhash.h"
#include "util/path.h"
#include "util/progress.h"
#include "util/system.h"
#include "util/time.h"
#include "util/vector.h"

#include "blender/deep_frame_output.h"
#include "kernel/integrator/deep_bounded_schema.h"
#include "blender/display_driver.h"
#include "blender/output_driver.h"
#include "blender/session.h"
#include "blender/sync.h"
#include "blender/util.h"

CCL_NAMESPACE_BEGIN

namespace {

bool image_format_is_exr_overscan_target(const blender::ImageFormatData &image_format)
{
  return ELEM(image_format.imtype,
              blender::R_IMF_IMTYPE_OPENEXR,
              blender::R_IMF_IMTYPE_MULTILAYER,
              blender::R_IMF_IMTYPE_DEEP_EXR);
}


bool offline_render_needs_overscan(blender::Scene *b_scene,
                                   const blender::RenderData *b_render,
                                   const bool has_deep_file_output)
{
  const bool has_scene = b_scene != nullptr;
  const bool has_render = b_render != nullptr;
  if (!has_scene || !has_render) {
    return false;
  }

  blender::PointerRNA scene_rna_ptr = RNA_id_pointer_create(&b_scene->id);
  blender::PointerRNA cscene = RNA_pointer_get(&scene_rna_ptr, "cycles");
  if (!RNA_boolean_get(&cscene, "use_overscan")) {
    return false;
  }

  if ((b_render->mode & blender::R_BORDER) != 0) {
    return false;
  }

  const bool is_direct_exr = has_render &&
                             image_format_is_exr_overscan_target(b_render->im_format);
  const bool has_exr_file_output = has_scene && blender::RE_scene_has_exr_file_output(b_scene);
  return is_direct_exr || has_exr_file_output || has_deep_file_output;
}

bool buffer_params_has_overscan(const BufferParams &buffer_params)
{
  return buffer_params.window_x != 0 || buffer_params.window_y != 0 ||
         buffer_params.width > buffer_params.full_width ||
         buffer_params.height > buffer_params.full_height || buffer_params.full_x < 0 ||
         buffer_params.full_y < 0 ||
         (buffer_params.full_x + buffer_params.width) > buffer_params.full_width ||
         (buffer_params.full_y + buffer_params.height) > buffer_params.full_height;
}

struct RenderDisplayWindow {
  bool has_display_window = false;
  int display_width = 0;
  int display_height = 0;
  int display_offset_x = 0;
  int display_offset_y = 0;
  int data_offset_x = 0;
  int data_offset_y = 0;
};

RenderDisplayWindow render_display_window_from_buffer_params(const BufferParams &buffer_params)
{
  RenderDisplayWindow display_window;
  if (!buffer_params_has_overscan(buffer_params)) {
    return display_window;
  }

  display_window.has_display_window = true;
  display_window.display_width = buffer_params.full_width;
  display_window.display_height = buffer_params.full_height;
  display_window.display_offset_x = 0;
  display_window.display_offset_y = 0;
  display_window.data_offset_x = buffer_params.full_x + min(buffer_params.window_x, 0);
  const int data_bottom = buffer_params.full_y + min(buffer_params.window_y, 0);
  /* Cycles buffer coordinates use a bottom-left origin, while OpenEXR windows use a top-left
   * origin. Account for the data height so cropped overscan is placed in the correct region. */
  display_window.data_offset_y = buffer_params.full_height - (data_bottom + buffer_params.height);
  return display_window;
}

bool render_output_filepath_for_still(const blender::Main *b_main,
                                      const blender::Scene *b_scene,
                                      const blender::RenderData *b_render,
                                      char filepath[FILE_MAX])
{
  if (!b_main || !b_scene || !b_render) {
    return false;
  }

  const char *relbase = blender::BKE_main_blendfile_path(b_main);
  blender::bke::path_templates::VariableMap template_variables;
  blender::BKE_blender_project_read_callback(b_main, [&](const blender::bke::BlenderProject *project) {
    blender::BKE_add_template_variables_general(template_variables, &b_scene->id, project);
  });
  blender::BKE_add_template_variables_for_render_path(template_variables, *b_scene);

  const blender::Vector<blender::bke::path_templates::Error> errors =
      blender::BKE_image_path_from_imformat(filepath,
                                            b_render->pic,
                                            relbase,
                                            &template_variables,
                                            b_scene->r.cfra,
                                            &b_render->im_format,
                                            (b_render->scemode & blender::R_EXTENSION) != 0,
                                            false,
                                            nullptr);
  return errors.is_empty();
}

void render_result_resize_for_overscan(blender::RenderResult *render_result,
                                       const BufferParams &buffer_params)
{
  if (!render_result || !buffer_params_has_overscan(buffer_params)) {
    return;
  }

  /* ViewLayers share this result. Only a changed raster invalidates its pass
   * buffers; clearing an unchanged raster would discard completed layers. */
  if (render_result->rectx == buffer_params.width &&
      render_result->recty == buffer_params.height)
  {
    return;
  }

  render_result->rectx = buffer_params.width;
  render_result->recty = buffer_params.height;
  render_result->passes_allocated = false;

  if (render_result->ibuf) {
    blender::IMB_freeImBuf(render_result->ibuf);
    render_result->ibuf = nullptr;
  }

  for (blender::RenderView *render_view =
           static_cast<blender::RenderView *>(render_result->views.first());
       render_view;
       render_view = render_view->next)
  {
    if (render_view->ibuf) {
      blender::IMB_freeImBuf(render_view->ibuf);
      render_view->ibuf = nullptr;
    }
  }

  for (blender::RenderLayer *render_layer =
           static_cast<blender::RenderLayer *>(render_result->layers.first());
       render_layer;
       render_layer = render_layer->next)
  {
    render_layer->rectx = buffer_params.width;
    render_layer->recty = buffer_params.height;

    for (blender::RenderPass *render_pass =
             static_cast<blender::RenderPass *>(render_layer->passes.first());
         render_pass;
         render_pass = render_pass->next)
    {
      render_pass->rectx = buffer_params.width;
      render_pass->recty = buffer_params.height;

      if (render_pass->ibuf) {
        blender::IMB_freeImBuf(render_pass->ibuf);
        render_pass->ibuf = nullptr;
      }
    }
  }
}

void render_result_apply_display_window(blender::RenderResult *render_result,
                                        const BufferParams &buffer_params)
{
  if (!render_result || !buffer_params_has_overscan(buffer_params)) {
    return;
  }

  /* Render passes allocate image buffers lazily. Ensure they exist before attaching the OpenEXR
   * display/data window metadata that compositor File Output nodes preserve. */
  blender::RE_render_result_passes_allocated_ensure(render_result);

  auto apply_to_image_buffer = [&](blender::ImBuf *image_buffer) {
    if (!image_buffer) {
      return;
    }

    const RenderDisplayWindow display_window = render_display_window_from_buffer_params(
        buffer_params);
    image_buffer->flags |= blender::ImBufFlags::HasDisplayWindow;
    image_buffer->display_size[0] = display_window.display_width;
    image_buffer->display_size[1] = display_window.display_height;
    image_buffer->display_offset[0] = display_window.display_offset_x;
    image_buffer->display_offset[1] = display_window.display_offset_y;
    image_buffer->data_offset[0] = display_window.data_offset_x;
    image_buffer->data_offset[1] = display_window.data_offset_y;
  };

  for (blender::RenderView *render_view =
           static_cast<blender::RenderView *>(render_result->views.first());
       render_view;
       render_view = render_view->next)
  {
    apply_to_image_buffer(render_view->ibuf);
  }

  for (blender::RenderLayer *render_layer =
           static_cast<blender::RenderLayer *>(render_result->layers.first());
       render_layer;
       render_layer = render_layer->next)
  {
    if (render_layer->deep_data) {
      const RenderDisplayWindow display_window = render_display_window_from_buffer_params(
          buffer_params);
      render_layer->deep_data->has_display_window = display_window.has_display_window;
      render_layer->deep_data->display_size[0] = display_window.display_width;
      render_layer->deep_data->display_size[1] = display_window.display_height;
      render_layer->deep_data->display_offset[0] = display_window.display_offset_x;
      render_layer->deep_data->display_offset[1] = display_window.display_offset_y;
      render_layer->deep_data->data_offset[0] = display_window.data_offset_x;
      render_layer->deep_data->data_offset[1] = display_window.data_offset_y;
    }

    for (blender::RenderPass *render_pass =
             static_cast<blender::RenderPass *>(render_layer->passes.first());
         render_pass;
         render_pass = render_pass->next)
    {
      apply_to_image_buffer(render_pass->ibuf);
    }
  }

  if (render_result->deep_data) {
    const RenderDisplayWindow display_window = render_display_window_from_buffer_params(
        buffer_params);
    render_result->deep_data->has_display_window = display_window.has_display_window;
    render_result->deep_data->display_size[0] = display_window.display_width;
    render_result->deep_data->display_size[1] = display_window.display_height;
    render_result->deep_data->display_offset[0] = display_window.display_offset_x;
    render_result->deep_data->display_offset[1] = display_window.display_offset_y;
    render_result->deep_data->data_offset[0] = display_window.data_offset_x;
    render_result->deep_data->data_offset[1] = display_window.data_offset_y;
  }
}

}  // namespace

DeviceTypeMask BlenderSession::device_override = DEVICE_MASK_ALL;
bool BlenderSession::headless = false;
bool BlenderSession::print_render_stats = false;

BlenderSession::BlenderSession(blender::RenderEngine &b_engine,
                               blender::UserDef &b_userpref,
                               blender::Main &b_data,
                               bool preview_osl)
    : session(nullptr),
      scene(nullptr),
      sync(nullptr),
      b_engine(b_engine),
      b_userpref(b_userpref),
      b_data(&b_data),
      b_render(RE_engine_get_render_data(b_engine.re)),
      b_depsgraph(nullptr),
      b_scene(nullptr),
      b_screen(nullptr),
      b_v3d(nullptr),
      b_rv3d(nullptr),
      width(0),
      height(0),
      pixelsize(1.0f),
      preview_osl(preview_osl),
      use_developer_ui(b_userpref.experimental.use_cycles_debug &&
                       (b_userpref.flag & blender::USER_DEVELOPER_UI) != 0)
{
  /* offline render */
  background = true;
  last_redraw_time = 0.0;
  start_resize_time = 0.0;
  last_status_time = 0.0;
}

BlenderSession::BlenderSession(blender::RenderEngine &b_engine,
                               blender::UserDef &b_userpref,
                               blender::Main &b_data,
                               blender::bScreen *b_screen,
                               blender::View3D *b_v3d,
                               blender::RegionView3D *b_rv3d,
                               const int width,
                               const int height)
    : session(nullptr),
      scene(nullptr),
      sync(nullptr),
      b_engine(b_engine),
      b_userpref(b_userpref),
      b_data(&b_data),
      b_render(nullptr),
      b_depsgraph(nullptr),
      b_scene(nullptr),
      b_screen(b_screen),
      b_v3d(b_v3d),
      b_rv3d(b_rv3d),
      width(width),
      height(height),
      pixelsize(blender::U.pixelsize),
      preview_osl(false),
      use_developer_ui(b_userpref.experimental.use_cycles_debug &&
                       (b_userpref.flag & blender::USER_DEVELOPER_UI) != 0)
{
  /* 3d view render */
  background = false;
  last_redraw_time = 0.0;
  start_resize_time = 0.0;
  last_status_time = 0.0;
}

BlenderSession::~BlenderSession()
{
  free_session();
}

void BlenderSession::create_session()
{
  const SessionParams session_params = BlenderSync::get_session_params(
      b_engine, b_userpref, *b_scene, background, pixelsize);
  const SceneParams scene_params = BlenderSync::get_scene_params(
      b_userpref, *b_data, *b_scene, background, use_developer_ui);

  /* reset status/progress */
  last_status = "";
  last_error = "";
  last_progress = -1.0;
  start_resize_time = 0.0;

  /* create session */
  session = make_unique<Session>(session_params, scene_params);
  session->progress.set_update_callback([this] { tag_redraw(); });
  session->progress.set_cancel_callback([this] { test_cancel(); });
  session->set_pause(view_paused);

  /* create scene */
  scene = session->scene.get();
  scene->name = BKE_id_name(b_scene->id);

  /* create sync */
  sync = make_unique<BlenderSync>(
      b_engine, *b_data, *b_scene, scene, !background, use_developer_ui, session->progress);
  if (b_v3d) {
    constexpr bool use_viewport_overscan = false;
    sync->sync_view(b_depsgraph, b_v3d, b_rv3d, width, height, use_viewport_overscan);
  }
  else {
    sync->sync_camera(*b_render, width, height, "", false);
  }

  /* set buffer parameters */
  const BufferParams buffer_params = BlenderSync::get_buffer_params(
      b_v3d,
      b_rv3d,
      b_scene,
      scene->camera,
      width,
      height,
      false);
  session->reset(session_params, buffer_params);

  /* Viewport and preview (as in, material preview) does not do tiled rendering, so can inform
   * engine that no tracking of the tiles state is needed.
   * The offline rendering will make a decision when tile is being written. The penalty of asking
   * the engine to keep track of tiles state is minimal, so there is nothing to worry about here
   * about possible single-tiled final render. */
  if ((b_engine.flag & blender::RE_ENGINE_PREVIEW) == 0 && !b_v3d) {
    b_engine.flag |= blender::RE_ENGINE_HIGHLIGHT_TILES;
  }
}

void BlenderSession::reset_session(blender::Main &b_data, blender::Depsgraph &b_depsgraph)
{
  /* Update data, scene and depsgraph pointers. These can change after undo. */
  this->b_data = &b_data;
  this->b_depsgraph = &b_depsgraph;
  this->b_scene = DEG_get_evaluated_scene(&b_depsgraph);
  if (sync) {
    sync->reset(*this->b_data, *this->b_scene);
  }

  if (preview_osl) {
    blender::PointerRNA scene_rna_ptr = RNA_id_pointer_create(&b_scene->id);
    blender::PointerRNA cscene = RNA_pointer_get(&scene_rna_ptr, "cycles");
    RNA_boolean_set(&cscene, "shading_system", preview_osl);
  }

  if (b_v3d) {
    this->b_render = &b_scene->r;
  }
  else {
    this->b_render = RE_engine_get_render_data(b_engine.re);
    width = render_resolution_x(*b_render);
    height = render_resolution_y(*b_render);
  }

  const bool is_new_session = (session == nullptr);
  if (is_new_session) {
    /* Initialize session and remember it was just created so not to
     * re-create it below.
     */
    create_session();
  }

  if (b_v3d) {
    /* NOTE: We need to create session, but all the code from below
     * will make viewport render to stuck on initialization.
     */
    return;
  }

  const SessionParams session_params = BlenderSync::get_session_params(
      b_engine, b_userpref, *b_scene, background, pixelsize);
  const SceneParams scene_params = BlenderSync::get_scene_params(
      b_userpref, b_data, *b_scene, background, use_developer_ui);

  if (scene->params.modified(scene_params) || session->params.modified(session_params) ||
      (this->b_render->mode & blender::R_PERSISTENT_DATA) == 0)
  {
    /* if scene or session parameters changed, it's easier to simply re-create
     * them rather than trying to distinguish which settings need to be updated
     */
    if (!is_new_session) {
      free_session();
      create_session();
    }
    return;
  }

  session->progress.reset();

  /* peak memory usage should show current render peak, not peak for all renders
   * made by this render session
   */
  session->stats.mem_peak = session->stats.mem_used;

  if (is_new_session) {
    /* Sync object should be re-created for new scene. */
    sync = make_unique<BlenderSync>(
        b_engine, b_data, *b_scene, scene, !background, use_developer_ui, session->progress);
  }
  else {
    /* Sync recalculations to do just the required updates. */
    sync->sync_recalc(b_depsgraph, b_screen, b_v3d, b_rv3d);
  }

  sync->sync_camera(*b_render, width, height, "", false);

  const BufferParams buffer_params = BlenderSync::get_buffer_params(
      nullptr, nullptr, b_scene, scene->camera, width, height, false);
  session->reset(session_params, buffer_params);

  /* reset time */
  start_resize_time = 0.0;

  {
    const thread_scoped_lock lock(draw_state_.mutex);
    draw_state_.last_pass_index = -1;
  }
}

void BlenderSession::free_session()
{
  if (session) {
    session->cancel(true);
  }

  sync.reset();
  session.reset();

  display_driver_ = nullptr;
}

void BlenderSession::full_buffer_written(string_view filename)
{
  full_buffer_files_.emplace_back(filename);
}

static void add_cryptomatte_layer(blender::RenderResult &b_rr, string name, string manifest)
{
  const string identifier = string_printf("%08x",
                                          util_murmur_hash3(name.c_str(), name.length(), 0));
  const string prefix = "cryptomatte/" + identifier.substr(0, 7) + "/";

  render_add_metadata(b_rr, prefix + "name", name);
  render_add_metadata(b_rr, prefix + "hash", "MurmurHash3_32");
  render_add_metadata(b_rr, prefix + "conversion", "uint32_to_float32");
  render_add_metadata(b_rr, prefix + "manifest", manifest);
}

void BlenderSession::stamp_view_layer_metadata(Scene *scene, const string &view_layer_name)
{
  blender::RenderResult *b_rr = RE_engine_get_result(&b_engine);
  const string prefix = "cycles." + view_layer_name + ".";

  /* Configured number of samples for the view layer. */
  BKE_render_result_stamp_data(
      b_rr, (prefix + "samples").c_str(), to_string(session->params.samples).c_str());

  /* Store ranged samples information. */
  /* TODO(sergey): Need to bring this information back. */
#if 0
  if (session->tile_manager.range_num_samples != -1) {
    b_rr.stamp_data_add_field((prefix + "range_start_sample").c_str(),
                              to_string(session->tile_manager.range_start_sample).c_str());
    b_rr.stamp_data_add_field((prefix + "range_num_samples").c_str(),
                              to_string(session->tile_manager.range_num_samples).c_str());
  }
#endif

  /* Write cryptomatte metadata. */
  if (scene->film->get_cryptomatte_passes() & CRYPT_OBJECT) {
    add_cryptomatte_layer(*b_rr,
                          view_layer_name + ".CryptoObject",
                          scene->object_manager->get_cryptomatte_objects(scene));
  }
  if (scene->film->get_cryptomatte_passes() & CRYPT_MATERIAL) {
    add_cryptomatte_layer(*b_rr,
                          view_layer_name + ".CryptoMaterial",
                          scene->shader_manager->get_cryptomatte_materials(scene));
  }
  if (scene->film->get_cryptomatte_passes() & CRYPT_ASSET) {
    add_cryptomatte_layer(*b_rr,
                          view_layer_name + ".CryptoAsset",
                          scene->object_manager->get_cryptomatte_assets(scene));
  }

  /* Store synchronization and bare-render times. */
  double total_time;
  double render_time;
  session->progress.get_time(total_time, render_time);
  BKE_render_result_stamp_data(
      b_rr, (prefix + "total_time").c_str(), time_human_readable_from_seconds(total_time).c_str());
  BKE_render_result_stamp_data(b_rr,
                               (prefix + "render_time").c_str(),
                               time_human_readable_from_seconds(render_time).c_str());
  BKE_render_result_stamp_data(b_rr,
                               (prefix + "synchronization_time").c_str(),
                               time_human_readable_from_seconds(total_time - render_time).c_str());
}

void BlenderSession::render(blender::Depsgraph &b_depsgraph_)
{
  b_depsgraph = &b_depsgraph_;
  direct_deep_without_compositor_ = false;
  skip_full_buffer_readback_for_background_direct_deep_ = false;

  if (session->progress.get_cancel()) {
    update_status_progress();
    return;
  }

  /* Create driver to write out render results. */
  ensure_display_driver_if_needed();
  auto output_driver = make_unique<BlenderOutputDriver>(b_engine);
  blender_output_driver = output_driver.get(); /* Store for deep recolor access. */
  session->set_output_driver(std::move(output_driver));

  session->full_buffer_written_cb = [&](string_view filename) { full_buffer_written(filename); };

  blender::ViewLayer &b_view_layer = *DEG_get_evaluated_view_layer(b_depsgraph);

  /* get buffer parameters */
  const SessionParams session_params = BlenderSync::get_session_params(
      b_engine, b_userpref, *b_scene, background, pixelsize);

  /* temporary render result to find needed passes and views */
  blender::RenderResult *b_rr = RE_engine_begin_result(
      &b_engine, 0, 0, 1, 1, b_view_layer.name, nullptr);
  blender::RenderLayer *b_rlay = b_rr->layers.first();

  {
    const thread_scoped_lock lock(draw_state_.mutex);
    b_rlay_name = b_view_layer.name;

    /* Signal that the display pass is to be updated. */
    draw_state_.last_pass_index = -1;
  }

  /* Compute render passes and film settings. */
  sync->sync_render_passes(*b_rlay, b_view_layer);

  const int num_views = b_rr->views.count();
  const bool is_multi_view = (num_views > 1);
  blender::Scene *input_scene = DEG_get_input_scene(b_depsgraph);
  blender::Scene *evaluated_scene = DEG_get_evaluated_scene(b_depsgraph);
  const BlenderDeepOutputRequirements deep_output = BlenderSync::get_deep_output_requirements(
      *input_scene, *evaluated_scene, false, b_view_layer.name, &b_engine);
  const bool requested_overscan = offline_render_needs_overscan(
      b_scene, b_render, deep_output.compositor);
  bool use_overscan = requested_overscan;
  if (use_overscan && is_multi_view) {
    RE_engine_report(&b_engine,
                     blender::RPT_WARNING,
                     "EXR overscan is not supported with multi-view rendering");
    use_overscan = false;
  }

  BufferParams buffer_params = BlenderSync::get_buffer_params(
      nullptr, nullptr, b_scene, scene->camera, width, height, use_overscan);
  render_result_resize_for_overscan(RE_engine_get_result(&b_engine), buffer_params);
  session->reset(session_params, buffer_params);

  const int deep_frame_number = evaluated_scene->r.cfra;
  const float deep_subframe = evaluated_scene->r.subframe;
  const int deep_direct_compression = evaluated_scene->r.im_format.exr_codec;
  const DeepCanonicalEncodeConfig deep_direct_config = deep_production_encode_config(
      evaluated_scene->r.im_format.deep_merge_tolerance,
      evaluated_scene->r.im_format.deep_alpha_merge_tolerance,
      evaluated_scene->r.im_format.depth == blender::R_IMF_CHAN_DEPTH_16 ?
          DeepCanonicalPrecision::Half :
          DeepCanonicalPrecision::Float,
      false);
  const bool compositor_needs_deep = deep_output.compositor;
  const bool is_deep_exr_format = deep_output.direct;
  const bool direct_deep_without_compositor = is_deep_exr_format && !compositor_needs_deep;
  const bool need_deep_output = deep_output.needed();
  direct_deep_without_compositor_ = direct_deep_without_compositor;
  skip_full_buffer_readback_for_background_direct_deep_ = background &&
                                                          direct_deep_without_compositor &&
                                                          !is_multi_view;
  std::string direct_deep_filepath;
  if (is_deep_exr_format) {
    char deep_filepath_cstr[FILE_MAX];
    if (render_output_filepath_for_still(b_data, evaluated_scene, b_render, deep_filepath_cstr)) {
      direct_deep_filepath = deep_filepath_cstr;
    }
    else {
      direct_deep_filepath = std::string(b_render->pic);
      const size_t dot_pos = direct_deep_filepath.rfind('.');
      if (dot_pos == std::string::npos || direct_deep_filepath.substr(dot_pos) != ".exr") {
        if (dot_pos != std::string::npos) {
          direct_deep_filepath = direct_deep_filepath.substr(0, dot_pos);
        }
        direct_deep_filepath += ".exr";
      }
    }
  }
  std::shared_ptr<DeepFrameProduction> frame_production;
  const size_t prior_deferred_views = deep_deferred_views_.size();
  std::shared_ptr<BlenderDeepFrameOutput> frame_output;
  std::shared_ptr<BlenderDeepFrameViews> frame_views;
  uint64_t frame_invocation = 0;
  std::optional<vector<DeepFrozenConsumer, DeepBudgetAllocator<DeepFrozenConsumer>>> frame_frozen;
  if (need_deep_output && session_params.device.type != DEVICE_OPTIX &&
      session_params.device.type != DEVICE_CPU)
  {
    session->progress.set_error("Deep rendering requires native OptiX or CPU");
    check_and_report_session_error();
    RE_engine_end_result(&b_engine, b_rr, true, false, false);
    return;
  }

  if (need_deep_output) {
    try {
      if (is_multi_view && requested_overscan)
        session->progress.set_error("Deep multi-view output requires native overscan support");
      int active_layers = 0;
      for (const auto &layer : input_scene->view_layers)
        active_layers += bool(layer.flag & blender::VIEW_LAYER_RENDER);
      if (is_deep_exr_format && active_layers > 1)
        session->progress.set_error(
            "Direct Deep EXR requires one render layer; use per-layer Deep File Output nodes");
      bool named_views = false;
      for (const auto &view : b_rr->views)
        named_views |= view.name[0] != '\0';
      if (named_views && is_deep_exr_format &&
          evaluated_scene->r.im_format.views_format != blender::R_IMF_VIEWS_INDIVIDUAL)
        session->progress.set_error("Deep EXR requires individual view files; packed stereo is unsupported");
      blender::RE_engine_foreach_deep_exr_file_output(
          &b_engine, input_scene, [&](const blender::RenderDeepOutputConsumer &output) {
            const auto *layer = static_cast<const blender::ViewLayer *>(
                BLI_findlink(&input_scene->view_layers, output.view_layer_id));
            if (named_views && output.scene == input_scene && layer &&
                string(layer->name) == b_rlay_name &&
                output.views_format != blender::R_IMF_VIEWS_INDIVIDUAL)
              session->progress.set_error("Deep EXR nodes require individual view files");
          });
      const size_t device_quota = session_params.deep_tile_budget_mb > 0 ?
          size_t(session_params.deep_tile_budget_mb) * 1024 * 1024 : SIZE_MAX;
      size_t host_quota = 0;
      const char *host_override = getenv("CYCLES_EXPERIMENTAL_DEEP_FRAME_HOST_BUDGET_MB");
      if (!deep_frame_budgets_) {
        if (!deep_host_memory_quota(system_available_ram(), host_override, host_quota))
          session->progress.set_error("Deep Frame host quota unavailable or invalid override");
        else
          deep_frame_budgets_.emplace(host_quota, device_quota);
      }
      else if (deep_frame_budgets_->device.quota() != device_quota ||
               (host_override && (!deep_host_memory_quota(0, host_override, host_quota) ||
                                  host_quota != deep_frame_budgets_->auxiliary.total_quota())))
        session->progress.set_error("Deep invocation quota changed before all layers/views finished");
      if (!session->progress.get_error()) {
        const auto &budget = deep_frame_budgets_->host;
        if (!deep_frame_budgets_->outputs)
          deep_frame_budgets_->outputs = std::allocate_shared<BlenderDeepOutputAddresses>(
              DeepBudgetAllocator<BlenderDeepOutputAddresses>(budget), budget);
        std::string output_error;
        if (!deep_frame_budgets_->outputs->healthy(output_error)) {
          session->progress.set_error(output_error);
          check_and_report_session_error();
          RE_engine_end_result(&b_engine, b_rr, true, false, false);
          return;
        }
        frame_views = std::allocate_shared<BlenderDeepFrameViews>(
            DeepBudgetAllocator<BlenderDeepFrameViews>(budget), budget, deep_frame_budgets_->outputs);
        frame_frozen.emplace(DeepBudgetAllocator<DeepFrozenConsumer>(budget));
        auto &frozen = *frame_frozen;
        const auto add_consumer = [&](const uint64_t source_key,
                                      const int compression,
                                      const DeepCanonicalEncodeConfig &config) {
          if (frozen.size() >= UINT32_MAX - 1)
            throw std::bad_alloc();
          frozen.push_back({uint32_t(frozen.size() + 1), source_key, 1, compression, config});
        };
        if (is_deep_exr_format)
          add_consumer(DEEP_DIRECT_CONSUMER_KEY, deep_direct_compression, deep_direct_config);
        blender::RE_engine_foreach_deep_exr_file_output(
            &b_engine, input_scene, [&](const blender::RenderDeepOutputConsumer &output) {
              const auto *layer = static_cast<const blender::ViewLayer *>(
                  BLI_findlink(&input_scene->view_layers, output.view_layer_id));
              if (output.scene != input_scene || !layer || string(layer->name) != b_rlay_name)
                return;
              add_consumer(output.source_key,
                           output.compression,
                           deep_production_encode_config(output.depth_tolerance,
                                                         output.alpha_tolerance,
                                                         output.half ?
                                                             DeepCanonicalPrecision::Half :
                                                             DeepCanonicalPrecision::Float,
                                                         output.alpha_only));
            });

        for (const auto &view : b_rr->views) {
          char path[FILE_MAX] = {};
          if (is_deep_exr_format)
            BKE_scene_multiview_view_filepath_get(
                b_render, direct_deep_filepath.c_str(), view.name, path);
          std::string error;
          if (!frame_views->register_view(view.name, path, error)) {
            session->progress.set_error(error);
            break;
          }
        }
        static std::atomic<uint64_t> invocation{1};
        frame_invocation = invocation.fetch_add(1);
      }
    }
    catch (const std::bad_alloc &) {
      session->progress.set_error("Deep Frame invocation registry quota exhausted");
    }
    if (session->progress.get_error()) {
      check_and_report_session_error();
      RE_engine_end_result(&b_engine, b_rr, true, false, false);
      return;
    }
  }

  for (const auto [view_index, b_view] : b_rr->views.enumerate()) {
    b_rview_name = b_view.name;

    buffer_params.layer = b_view_layer.name;
    buffer_params.view = b_rview_name;

    /* set the current view */
    RE_engine_active_view_set(&b_engine, b_rview_name.c_str());

    /* Force update in this case, since the camera transform on each frame changes
     * in different views. This could be optimized by somehow storing the animated
     * camera transforms separate from the fixed stereo transform. */
    if ((scene->need_motion() != Scene::MOTION_NONE) && view_index > 0) {
      sync->tag_update();
    }

    /* update scene */
    sync->sync_camera(*b_render, width, height, b_rview_name.c_str(), use_overscan);
    sync->sync_data(*b_render,
                    *b_depsgraph,
                    b_screen,
                    b_v3d,
                    b_rv3d,
                    width,
                    height,
                    session_params.denoise_device);



    /* At the moment we only free if we are not doing multi-view
     * (or if we are rendering the last view). See #58142/D4239 for discussion.
     */
    const bool can_free_cache = (view_index == num_views - 1);
    if (can_free_cache) {
      sync->free_data_after_sync(*b_depsgraph);
    }

    builtin_images_load();

    /* Attempt to free all data which is held by Blender side, since at this
     * point we know that we've got everything to render current view layer.
     */
    if (can_free_cache) {
      free_blender_memory_if_possible();
    }

    /* Make sure all views have different noise patterns. - hardcoded value just to make it
     * random
     */
    if (view_index != 0) {
      int seed = scene->integrator->get_seed();
      seed += hash_uint2(seed, hash_uint2(view_index * 0xdeadbeef, 0));
      scene->integrator->set_seed(seed);
    }

    /* Update number of samples per layer. */
    const int samples = sync->get_layer_samples();
    const bool bound_samples = sync->get_layer_bound_samples();

    SessionParams effective_session_params = session_params;
    if (samples != 0 && (!bound_samples || (samples < session_params.samples))) {
      effective_session_params.samples = samples;
    }

    /* Update session itself. */
    session->reset(effective_session_params, buffer_params);

    if (need_deep_output) {
      try {
        DeepFrameKey key;
        key.invocation = frame_invocation;
        key.scene_revision = key.invocation;
        key.camera = uint64_t(reinterpret_cast<uintptr_t>(scene->camera));
        key.simple_mode = session_params.deep_simple_mode;
        key.frame = deep_frame_number;
        memcpy(&key.subframe_bits, &deep_subframe, sizeof(key.subframe_bits));
        key.view = view_index;
        key.view_layer = util_murmur_hash3(b_rlay_name.c_str(), b_rlay_name.size(), 0);
        const int2 native_to_canonical = make_int2(min(buffer_params.window_x, 0),
                                                   min(buffer_params.window_y, 0));
        const DeepRasterWindow raster{buffer_params.full_x + native_to_canonical.x,
                                      buffer_params.full_y + native_to_canonical.y,
                                      uint32_t(buffer_params.width),
                                      uint32_t(buffer_params.height)};
        const size_t available_host = system_available_ram();
        const char *host_override = getenv("CYCLES_EXPERIMENTAL_DEEP_FRAME_HOST_BUDGET_MB");
        const DeepMemoryBudget &budget = deep_frame_budgets_->host;
        const DeepMemoryBudget &device_budget = deep_frame_budgets_->device;
        std::fprintf(stderr,
                     "DEEP_FRAME_MEMORY_DOMAINS available_host=%llu host_quota=%llu "
                     "device_quota=%llu device_base=%llu host_override=%d\n",
                     static_cast<unsigned long long>(available_host),
                     static_cast<unsigned long long>(budget.quota()),
                     static_cast<unsigned long long>(device_budget.quota()),
                     static_cast<unsigned long long>(device_budget.used()),
                     int(host_override != nullptr));
        const auto &frozen = *frame_frozen;
        const bool needs_rgb = std::any_of(frozen.begin(), frozen.end(), [](const auto &consumer) {
          return !consumer.config.alpha_only;
        });
        const uint32_t policy = !needs_rgb ? 1u : key.simple_mode ? 2u : 3u;
        key.policy_revision = (uint64_t(DEEP_BOUNDED_SCHEMA) << 32) | policy;
        vector<uint32_t, DeepBudgetAllocator<uint32_t>> consumers{
            DeepBudgetAllocator<uint32_t>(budget)};
        double alpha_budget = 1.0;
        for (const auto &consumer : frozen) {
          consumers.push_back(consumer.id);
          alpha_budget = std::isfinite(consumer.config.alpha_tolerance) ?
                             std::min(alpha_budget, consumer.config.alpha_tolerance) :
                             consumer.config.alpha_tolerance;
        }
        if (consumers.empty()) {
          session->progress.set_error(
              "No matching frozen Deep consumer for this frame/view layer");
          break;
        }
        DeepNativeCurvePolicy curve_policy;
        /* Bounded adapters publish canonical host payloads. The historical
         * curve reconstruction remains a reference-library test target only. */
        std::fprintf(stderr,
                     "DEEP_FRAME_CURVE_BUDGET alpha=%.17g repr_alpha=%.17g repr_rgb=%.17g\n",
                     alpha_budget,
                     curve_policy.transmission_error,
                     curve_policy.rgb_error);
        frame_production = std::allocate_shared<DeepFrameProduction>(
            DeepBudgetAllocator<DeepFrameProduction>(budget),
            key,
            raster,
            budget,
            device_budget,
            std::span<const uint32_t>(consumers),
            false /* Publish canonical proof without duplicated raw curve sources. */,
            native_to_canonical,
            curve_policy,
            DeepProductionRoute::Bounded);
        frame_production->set_bounded_max_samples(uint32_t(max(effective_session_params.samples, 1)));
        if (const auto status = frame_production->configure_consumers(frozen); !status) {
          session->progress.set_error(status.message);
          break;
        }
        const bool bounded_ready = session_params.device.type == DEVICE_CPU ?
                                       frame_production->enable_cpu_processing() :
                                       frame_production->enable_gpu_processing();
        if (!bounded_ready) {
          session->progress.set_error("Failed to enable bounded Deep numerical processing");
          break;
        }
        for (const auto &consumer : frozen)
          std::fprintf(stderr,
                       "DEEP_FRAME_FROZEN_CONSUMER id=%u source_key=%llu version=%llu "
                       "alpha_only=%d alpha=%.17g depth=%.17g half=%d codec=%d\n",
                       consumer.id,
                       static_cast<unsigned long long>(consumer.source_key),
                       static_cast<unsigned long long>(consumer.config_version),
                       int(consumer.config.alpha_only),
                       consumer.config.alpha_tolerance,
                       consumer.config.depth_tolerance,
                       int(consumer.config.precision == DeepCanonicalPrecision::Half),
                       consumer.compression);
        const RenderDisplayWindow display = render_display_window_from_buffer_params(
            buffer_params);
        frame_output = std::allocate_shared<BlenderDeepFrameOutput>(
            DeepBudgetAllocator<BlenderDeepFrameOutput>(budget),
            frame_production,
            raster,
            BlenderDeepFrameWindow{display.has_display_window,
                                   display.display_width,
                                   display.display_height,
                                   display.display_offset_x,
                                   display.display_offset_y,
                                   display.data_offset_x,
                                   display.data_offset_y},
            key);
        std::string view_error;
        if (!frame_views->bind_view(b_rview_name, frame_output, view_error)) {
          session->progress.set_error(view_error);
          break;
        }
        std::fprintf(stderr,
                     "DEEP_FRAME_VIEW_OWNER invocation=%llu view_index=%llu layer=%llu name=%s "
                     "host_used=%llu device_used=%llu\n",
                     static_cast<unsigned long long>(key.invocation),
                     static_cast<unsigned long long>(key.view),
                     static_cast<unsigned long long>(key.view_layer),
                     b_rview_name.c_str(),
                     static_cast<unsigned long long>(budget.used()),
                     static_cast<unsigned long long>(device_budget.used()));
        if (!frame_production->error() ||
            !session->set_deep_frame_capture_consumer(frame_production.get()))
        {
          if (!frame_production->error())
            session->progress.set_error(frame_production->error().message);
          break;
        }
      }
      catch (const std::bad_alloc &) {
        session->progress.set_error("Deep Frame invocation quota exhausted");
        break;
      }
    }

    /* render */
    if ((b_engine.flag & blender::RE_ENGINE_PREVIEW) == 0 && background && print_render_stats) {
      scene->enable_update_stats();
    }

    const size_t first_view_buffer = full_buffer_files_.size();
    session->start();
    session->wait();
    if (need_deep_output)
      session->set_deep_frame_capture_consumer(nullptr);

    if ((b_engine.flag & blender::RE_ENGINE_PREVIEW) == 0 && background && print_render_stats) {
      RenderStats stats;
      session->collect_statistics(&stats);
      printf("Render statistics:\n%s\n", stats.full_report().c_str());
    }

    if (session->progress.get_cancel() || session->progress.get_error()) {
      break;
    }
    if (need_deep_output) {
      std::string error;
      if (frame_production->awaits_final_bounded_beauty()) {
        if (full_buffer_files_.size() != first_view_buffer + 1) {
          session->progress.set_error("Deep Simple requires one final native Film file per view");
          break;
        }
        deep_deferred_views_.push_back({first_view_buffer, frame_production});
      }
      if (!frame_output->finish_inputs(error)) {
        session->progress.set_error(error);
        break;
      }
    }
  }

  /* Initialization can fail before start()/wait() ever publishes a render result.
   * Report that failure before metadata/compositor finalization, including when no
   * production owner was constructed. An empty result is not a completed frame. */
  if (need_deep_output &&
      (session->progress.get_error() || session->progress.get_cancel()))
  {
    session->set_deep_frame_capture_consumer(nullptr);
    if (frame_production)
      frame_production->pipeline().cancel();
    if (frame_views)
      frame_views->cancel();
    check_and_report_session_error();
    RE_engine_end_result(&b_engine, b_rr, true, false, false);
    return;
  }

  /* Finalize deep output if enabled or Deep EXR format selected - write deep EXR file.
   * Also finalize for compositor Deep EXR File Output nodes. */
  const bool finalize_deep = (is_deep_exr_format || compositor_needs_deep);
  if (finalize_deep && frame_views) {
    std::string error;
    if (!frame_views->seal_inputs(error))
      session->progress.set_error(error);
    if (!session->progress.get_error() && is_deep_exr_format) {
      const bool half = deep_direct_config.precision == DeepCanonicalPrecision::Half;
      const float depth = float(deep_direct_config.depth_tolerance);
      const float alpha = float(deep_direct_config.alpha_tolerance);
      if (deep_deferred_views_.size() != prior_deferred_views) {
        deep_deferred_direct_.push_back({frame_views, deep_direct_compression, half, depth, alpha});
      }
      else if (!frame_views->write_direct(deep_direct_compression, half, depth, alpha, error)) {
        session->progress.set_error(error);
      }
    }
    if (!session->progress.get_error()) {
      blender::RenderResult *result = RE_engine_get_result(&b_engine);
      blender::RenderLayer *layer = result ? RE_GetRenderLayer(result, b_rlay_name.c_str()) : nullptr;
      if (!layer)
        session->progress.set_error("Missing render layer for canonical Deep consumer");
      else {
        auto data = make_unique<blender::RenderDeepData>();
        data->canonical_source = frame_views;
        if (layer->deep_data && layer->deep_data_owned)
          delete layer->deep_data;
        layer->deep_data = data.release();
        layer->deep_data_owned = true;
        layer->deep_width = buffer_params.window_width;
        layer->deep_height = buffer_params.window_height;
        if (result->deep_data && result->deep_data_owned)
          delete result->deep_data;
        result->deep_data = layer->deep_data;
        result->deep_data_owned = false;
        result->deep_width = layer->deep_width;
        result->deep_height = layer->deep_height;
      }
    }
    if (session->progress.get_error())
      frame_views->cancel();
    check_and_report_session_error();
  }

  const bool apply_render_result_display_window = use_overscan &&
                                                  !(is_deep_exr_format && !compositor_needs_deep);
  if (apply_render_result_display_window) {
    render_result_apply_display_window(RE_engine_get_result(&b_engine), buffer_params);
  }

  /* add metadata */
  stamp_view_layer_metadata(scene, b_rlay_name);

  /* free result without merging */
  RE_engine_end_result(&b_engine, b_rr, true, false, false);

  /* When tiled rendering is used there will be no "write" done for the tile. Forcefully clear
   * highlighted tiles now, so that the highlight will be removed while processing full frame
   * from file. */
  RE_engine_tile_highlight_clear_all(&b_engine);

  double total_time;
  double render_time;
  session->progress.get_time(total_time, render_time);
  LOG_INFO << "Total render time: " << total_time;
  LOG_INFO << "Render time (without synchronization): " << render_time;
}

void BlenderSession::render_frame_finish()
{
  /* Processing of all layers and views is done. Clear the strings so that we can communicate
   * progress about reading files and denoising them. */
  b_rlay_name = "";
  b_rview_name = "";

  if ((b_render->mode & blender::R_PERSISTENT_DATA) == 0) {
    /* Free the sync object so that it can properly dereference nodes from the scene graph before
     * the graph is freed. */
    sync.reset();

    session->device_free();
  }

  const bool skip_full_buffer_readback = skip_full_buffer_readback_for_background_direct_deep_;
  for (size_t i = 0; i < full_buffer_files_.size(); ++i) {
    const auto deferred = std::find_if(deep_deferred_views_.begin(), deep_deferred_views_.end(),
                                      [&](const auto &view) { return view.file_index == i; });
    if (!skip_full_buffer_readback || deferred != deep_deferred_views_.end()) {
      session->process_full_buffer_from_disk(
          full_buffer_files_[i],
          deferred == deep_deferred_views_.end() ? nullptr : deferred->production.get());
      if (check_and_report_session_error()) {
        break;
      }
    }
  }
  for (const auto &pending : deep_deferred_direct_) {
    if (session->progress.get_error() || session->progress.get_cancel()) {
      pending.views->cancel();
      continue;
    }
    std::string error;
    if (!pending.views->write_direct(pending.compression, pending.half, pending.depth,
                                     pending.alpha, error))
    {
      session->progress.set_error(error);
      pending.views->cancel();
      check_and_report_session_error();
    }
  }
  deep_deferred_direct_.clear();
  deep_deferred_views_.clear();

  for (const string_view filename : full_buffer_files_) {
    path_remove(filename);
  }

  /* Clear output driver. */
  session->set_output_driver(nullptr);
  session->full_buffer_written_cb = nullptr;

  /* The display driver is the source of drawing context for both drawing and possible graphics
   * interoperability objects in the path trace. Once the frame is finished the OpenGL context
   * might be freed form Blender side. Need to ensure that all GPU resources are freed prior to
   * that point.
   * Ideally would only do this when OpenGL context is actually destroyed, but there is no way to
   * know when this happens (at least in the code at the time when this comment was written).
   * The penalty of re-creating resources on every frame is unlikely to be noticed. */
  display_driver_ = nullptr;
  session->set_display_driver(nullptr);

  /* All the files are handled.
   * Clear the list so that this session can be re-used by Persistent Data. */
  full_buffer_files_.clear();
  deep_frame_budgets_.reset();
}

static bool bake_setup_pass(Scene *scene, const string &bake_type, const int bake_filter)
{
  Integrator *integrator = scene->integrator;
  Film *film = scene->film;

  const bool filter_direct = (bake_filter & blender::R_BAKE_PASS_FILTER_DIRECT) != 0;
  const bool filter_indirect = (bake_filter & blender::R_BAKE_PASS_FILTER_INDIRECT) != 0;
  const bool filter_color = (bake_filter & blender::R_BAKE_PASS_FILTER_COLOR) != 0;

  PassType type = PASS_NONE;
  bool use_direct_light = false;
  bool use_indirect_light = false;
  bool include_albedo = false;

  /* Data passes. */
  if (bake_type == "POSITION") {
    type = PASS_POSITION;
  }
  else if (bake_type == "NORMAL") {
    type = PASS_NORMAL;
  }
  else if (bake_type == "UV") {
    type = PASS_UV;
  }
  else if (bake_type == "ROUGHNESS") {
    type = PASS_ROUGHNESS;
  }
  else if (bake_type == "EMIT") {
    type = PASS_EMISSION;
  }
  /* Environment pass. */
  else if (bake_type == "ENVIRONMENT") {
    type = PASS_BACKGROUND;
  }
  /* AO pass. */
  else if (bake_type == "AO") {
    type = PASS_AO;
  }
  /* Shadow pass. */
  else if (bake_type == "SHADOW") {
    /* Bake as combined pass, together with marking the object as a shadow catcher. */
    type = PASS_SHADOW_CATCHER;
    film->set_use_approximate_shadow_catcher(true);

    use_direct_light = true;
    use_indirect_light = true;
    include_albedo = true;

    integrator->set_use_diffuse(true);
    integrator->set_use_glossy(true);
    integrator->set_use_transmission(true);
    integrator->set_use_emission(true);
  }
  /* Combined pass. */
  else if (bake_type == "COMBINED") {
    type = PASS_COMBINED;
    film->set_use_approximate_shadow_catcher(true);

    use_direct_light = filter_direct;
    use_indirect_light = filter_indirect;
    include_albedo = filter_color;

    integrator->set_use_diffuse((bake_filter & blender::R_BAKE_PASS_FILTER_DIFFUSE) != 0);
    integrator->set_use_glossy((bake_filter & blender::R_BAKE_PASS_FILTER_GLOSSY) != 0);
    integrator->set_use_transmission((bake_filter & blender::R_BAKE_PASS_FILTER_TRANSM) != 0);
    integrator->set_use_emission((bake_filter & blender::R_BAKE_PASS_FILTER_EMIT) != 0);
  }
  /* Light component passes. */
  else if ((bake_type == "DIFFUSE") || (bake_type == "GLOSSY") || (bake_type == "TRANSMISSION")) {
    use_direct_light = filter_direct;
    use_indirect_light = filter_indirect;
    include_albedo = filter_color;

    integrator->set_use_diffuse(bake_type == "DIFFUSE");
    integrator->set_use_glossy(bake_type == "GLOSSY");
    integrator->set_use_transmission(bake_type == "TRANSMISSION");

    if (bake_type == "DIFFUSE") {
      if (filter_direct && filter_indirect) {
        type = PASS_DIFFUSE;
      }
      else if (filter_direct) {
        type = PASS_DIFFUSE_DIRECT;
      }
      else if (filter_indirect) {
        type = PASS_DIFFUSE_INDIRECT;
      }
      else {
        type = PASS_DIFFUSE_COLOR;
      }
    }
    else if (bake_type == "GLOSSY") {
      if (filter_direct && filter_indirect) {
        type = PASS_GLOSSY;
      }
      else if (filter_direct) {
        type = PASS_GLOSSY_DIRECT;
      }
      else if (filter_indirect) {
        type = PASS_GLOSSY_INDIRECT;
      }
      else {
        type = PASS_GLOSSY_COLOR;
      }
    }
    else if (bake_type == "TRANSMISSION") {
      if (filter_direct && filter_indirect) {
        type = PASS_TRANSMISSION;
      }
      else if (filter_direct) {
        type = PASS_TRANSMISSION_DIRECT;
      }
      else if (filter_indirect) {
        type = PASS_TRANSMISSION_INDIRECT;
      }
      else {
        type = PASS_TRANSMISSION_COLOR;
      }
    }
  }

  if (type == PASS_NONE) {
    return false;
  }

  /* Create pass. */
  Pass *pass = scene->create_node<Pass>();
  pass->set_name(ustring("Combined"));
  pass->set_type(type);
  pass->set_include_albedo(include_albedo);

  /* Disable direct indirect light for performance when not needed. */
  integrator->set_use_direct_light(use_direct_light);
  integrator->set_use_indirect_light(use_indirect_light);

  /* Disable denoiser if the pass does not support it.
   * For the passes which support denoising follow the user configuration. */
  const PassInfo pass_info = Pass::get_info(type);
  if (integrator->get_use_denoise() && !pass_info.support_denoise) {
    integrator->set_use_denoise(false);
  }

  return true;
}

void BlenderSession::bake(blender::Depsgraph &b_depsgraph_,
                          blender::Object &b_object,
                          const string &bake_type,
                          const int bake_filter,
                          const int bake_width,
                          const int bake_height)
{
  b_depsgraph = &b_depsgraph_;

  /* Get session parameters. */
  const SessionParams session_params = BlenderSync::get_session_params(
      b_engine, b_userpref, *b_scene, background, pixelsize);

  /* Initialize bake manager, before we load the baking kernels. */
  scene->bake_manager->set_baking(scene, true);

  session->set_display_driver(nullptr);
  session->set_output_driver(make_unique<BlenderOutputDriver>(b_engine));
  session->full_buffer_written_cb = [&](string_view filename) { full_buffer_written(filename); };

  /* Sync scene. */
  sync->set_bake_target(b_object);
  sync->sync_camera(*b_render, width, height, "", false);
  sync->sync_data(*b_render,
                  *b_depsgraph,
                  b_screen,
                  b_v3d,
                  b_rv3d,
                  width,
                  height,
                  session_params.denoise_device);

  /* Save the current state of the denoiser, as it might be disabled by the pass configuration
   * (for passed which do not support denoising). */
  Integrator *integrator = scene->integrator;
  const bool was_denoiser_enabled = integrator->get_use_denoise();

  /* Add render pass that we want to bake, and name it Combined so that it is
   * used as that on the Blender side. */
  if (!bake_setup_pass(scene, bake_type, bake_filter)) {
    session->cancel(true);
  }

  /* Always use transparent background for baking. */
  scene->background->set_transparent(true);

  if (!session->progress.get_cancel()) {
    /* Load built-in images from Blender. */
    builtin_images_load();
  }

  /* Object might have been disabled for rendering or excluded in some
   * other way, in that case Blender will report a warning afterwards. */
  Object *bake_object = nullptr;
  if (!session->progress.get_cancel()) {
    for (Object *ob : scene->objects) {
      if (ob->get_is_bake_target()) {
        bake_object = ob;
        break;
      }
    }
  }

  /* For the shadow pass, temporarily mark the object as a shadow catcher. */
  const bool was_shadow_catcher = (bake_object) ? bake_object->get_is_shadow_catcher() : false;
  if (bake_object && bake_type == "SHADOW") {
    bake_object->set_is_shadow_catcher(true);
  }

  if (bake_object && !session->progress.get_cancel()) {
    /* Get buffer parameters. */
    BufferParams buffer_params;
    buffer_params.width = bake_width;
    buffer_params.height = bake_height;
    buffer_params.window_width = bake_width;
    buffer_params.window_height = bake_height;
    /* Unique layer name for multi-image baking. */
    buffer_params.layer = string_printf("bake_%d\n", bake_id++);

    /* Update session. */
    session->reset(session_params, buffer_params);

    session->progress.set_update_callback([this] { update_bake_progress(); });
  }

  /* Perform bake. Check cancel to avoid crash with incomplete scene data. */
  if (bake_object && !session->progress.get_cancel()) {
    session->start();
    session->wait();
  }

  /* Restore object state. */
  if (bake_object) {
    bake_object->set_is_shadow_catcher(was_shadow_catcher);
  }

  /* Restore the state of denoiser to before it was possibly disabled by the pass, so that the
   * next baking pass can use the original value. */
  integrator->set_use_denoise(was_denoiser_enabled);
}

void BlenderSession::synchronize(blender::Depsgraph &b_depsgraph_)
{
  /* only used for viewport render */
  if (!b_v3d) {
    return;
  }

  /* on session/scene parameter changes, we recreate session entirely */
  const SessionParams session_params = BlenderSync::get_session_params(
      b_engine, b_userpref, *b_scene, background, pixelsize);
  const SceneParams scene_params = BlenderSync::get_scene_params(
      b_userpref, *b_data, *b_scene, background, use_developer_ui);

  if (session->params.modified(session_params) || scene->params.modified(scene_params)) {
    free_session();
    create_session();
  }

  ensure_display_driver_if_needed();

  /* increase samples and render time, but never decrease */
  session->set_samples(session_params.samples);
  session->set_time_limit(session_params.time_limit);

  /* copy recalc flags, outside of mutex so we can decide to do the real
   * synchronization at a later time to not block on running updates */
  sync->sync_recalc(b_depsgraph_, b_screen, b_v3d, b_rv3d);

  /* don't do synchronization if on pause */
  if (view_paused) {
    tag_update();
    return;
  }

  /* try to acquire mutex. if we don't want to or can't, come back later */
  if (!session->ready_to_reset() || !session->scene->mutex.try_lock()) {
    tag_update();
    return;
  }

  /* data and camera synchronize */
  b_depsgraph = &b_depsgraph_;

  sync->sync_data(*b_render,
                  *b_depsgraph,
                  b_screen,
                  b_v3d,
                  b_rv3d,
                  width,
                  height,
                  session_params.denoise_device);

  if (b_rv3d) {
    constexpr bool use_viewport_overscan = false;
    sync->sync_view(b_depsgraph, b_v3d, b_rv3d, width, height, use_viewport_overscan);
  }
  else {
    sync->sync_camera(*b_render, width, height, "", false);
  }

  /* get buffer parameters */
  const BufferParams buffer_params = BlenderSync::get_buffer_params(
      b_v3d,
      b_rv3d,
      b_scene,
      scene->camera,
      width,
      height,
      false);

  /* reset if needed */
  if (scene->need_reset()) {
    session->reset(session_params, buffer_params);

    /* After session reset, so device is not accessing image data anymore. */
    builtin_images_load();

    /* reset time */
    start_resize_time = 0.0;
  }

  /* unlock */
  session->scene->mutex.unlock();

  /* Start rendering thread, if it's not running already. Do this
   * after all scene data has been synced at least once. */
  session->start();
}

void BlenderSession::draw(blender::bScreen &b_screen, blender::SpaceImage &space_image)
{
  if (!session || !session->scene) {
    /* Offline render drawing does not force the render engine update, which means it's possible
     * that the Session is not created yet. */
    return;
  }

  const thread_scoped_lock lock(draw_state_.mutex);

  const int pass_index = space_image.iuser.pass;
  if (pass_index != draw_state_.last_pass_index) {
    blender::RenderPass *b_display_pass = RE_engine_pass_by_index_get(
        &b_engine, b_rlay_name.c_str(), pass_index);
    if (!b_display_pass) {
      /* Fall back to displaying the first pass, like image editor drawing does too. */
      b_display_pass = RE_engine_pass_by_index_get(&b_engine, b_rlay_name.c_str(), 0);
    }
    if (!b_display_pass) {
      return;
    }

    Scene *scene = session->scene.get();

    /* Only try to lock, so the user interface stays responsive while
     * the session thread holds the mutex. */
    const thread_scoped_lock lock(scene->mutex, std::try_to_lock);
    if (!lock) {
      return;
    }

    const Pass *pass = Pass::find(scene->passes, b_display_pass->name);
    if (!pass) {
      return;
    }

    scene->film->set_display_pass(pass->get_type());

    draw_state_.last_pass_index = pass_index;
  }

  if (display_driver_) {
    blender::PointerRNA space_image_rna_ptr = RNA_pointer_create_id_subdata(
        b_screen.id, blender::RNA_SpaceImageEditor, &space_image);
    float zoom[2];
    RNA_float_get_array(&space_image_rna_ptr, "zoom", zoom);
    display_driver_->set_zoom(zoom[0], zoom[1]);
  }

  session->draw();
}

void BlenderSession::view_pause(const bool pause)
{
  view_paused = pause;
  session->set_pause(pause);
}

void BlenderSession::view_draw(const int w, const int h)
{
  /* Update navigating state. */
  const bool dimensions_changed = (width != w || height != h || pixelsize != blender::U.pixelsize);
  const bool is_navigating = region_view3d_navigating_or_transforming(b_rv3d) ||
                             dimensions_changed;
  session->set_navigating(is_navigating);

  /* before drawing, we verify camera and viewport size changes, because
   * we do not get update callbacks for those, we must detect them here */
  if (session->ready_to_reset()) {
    bool reset = false;

    /* If dimensions changed, reset. We need to check pixel size here because
     * it's only valid during drawing, as it can change per window. */
    if (dimensions_changed) {
      if (start_resize_time == 0.0) {
        /* don't react immediately to resizes to avoid flickery resizing
         * of the viewport, and some window managers changing the window
         * size temporarily on unminimize */
        start_resize_time = time_dt();
        tag_redraw();
      }
      else if (time_dt() - start_resize_time < 0.2) {
        tag_redraw();
      }
      else {
        width = w;
        height = h;
        pixelsize = blender::U.pixelsize;
        reset = true;
      }
    }

    /* try to acquire mutex. if we can't, come back later */
    if (!session->scene->mutex.try_lock()) {
      tag_update();
    }
    else {
      /* update camera from 3d view */

      constexpr bool use_viewport_overscan = false;
      sync->sync_view(b_depsgraph, b_v3d, b_rv3d, width, height, use_viewport_overscan);

      if (scene->camera->is_modified()) {
        reset = true;
      }

      session->scene->mutex.unlock();
    }

    /* reset if requested */
    if (reset) {
      const SessionParams session_params = BlenderSync::get_session_params(
          b_engine, b_userpref, *b_scene, background, pixelsize);
      const BufferParams buffer_params = BlenderSync::get_buffer_params(
          b_v3d,
          b_rv3d,
          b_scene,
          scene->camera,
          width,
          height,
          false);

      if (view_paused == false) {
        session->reset(session_params, buffer_params);
        start_resize_time = 0.0;
      }
    }
  }
  else {
    tag_update();
  }

  /* update status and progress for 3d view draw */
  update_status_progress();

  /* draw */
  session->draw();
}

void BlenderSession::get_status(string &status, string &substatus)
{
  session->progress.get_status(status, substatus);
}

void BlenderSession::get_progress(double &progress, double &total_time, double &render_time)
{
  session->progress.get_time(total_time, render_time);
  progress = session->progress.get_progress();
}

void BlenderSession::update_bake_progress()
{
  const double progress = session->progress.get_progress();

  if (progress != last_progress) {
    RE_engine_update_progress(&b_engine, (float)progress);
    last_progress = progress;
  }
}

void BlenderSession::update_status_progress()
{
  string timestatus;
  string status;
  string substatus;
  get_status(status, substatus);
  if (background && !substatus.empty()) {
    status += " | " + substatus;
  }

  double progress;
  double total_time;
  double render_time;
  get_progress(progress, total_time, render_time);

  const float mem_used = (float)session->stats.mem_used / 1024.0f / 1024.0f;
  const float mem_peak = (float)session->stats.mem_peak / 1024.0f / 1024.0f;
  if (background) {

    if (progress > 0) {
      const double remaining_time = session->get_estimated_remaining_time();
      if (remaining_time > 0) {
        timestatus = "Remaining: " + time_human_readable_from_seconds(remaining_time) + " | ";
      }
    }

    timestatus += string_printf("Mem: %dM | ", (int)ceilf(mem_used));
  }

  const double current_time = time_dt();
  /* When rendering in a window, redraw the status at least once per second to keep things
   * up to date. For headless rendering, only report when something significant changes to
   * keep the console output readable. */
  if (status != last_status || (!headless && (current_time - last_status_time) > 1.0)) {
    RE_engine_update_stats(&b_engine, "", (timestatus + status).c_str());
    RE_engine_update_memory_stats(&b_engine, mem_used, mem_peak);
    last_status = status;
    last_status_time = current_time;
  }
  if (progress != last_progress) {
    RE_engine_update_progress(&b_engine, (float)progress);
    last_progress = progress;
  }

  check_and_report_session_error();
}

bool BlenderSession::check_and_report_session_error()
{
  if (!session->progress.get_error()) {
    return false;
  }

  const string error = session->progress.get_error_message();
  if (error != last_error) {
    /* TODO(sergey): Currently C++ RNA API doesn't let us to use mnemonic name for the variable.
     * Would be nice to have this figured out.
     *
     * For until then, 1 << 5 means RPT_ERROR. */
    RE_engine_report(&b_engine, 1 << 5, error.c_str());
    RE_engine_set_error_message(&b_engine, error.c_str());
    last_error = error;
  }

  return true;
}

void BlenderSession::tag_update()
{
  /* tell blender that we want to get another update callback */
  b_engine.flag |= blender::RE_ENGINE_DO_UPDATE;
}

void BlenderSession::tag_redraw()
{
  if (background) {
    /* update stats and progress, only for background here because
     * in 3d view we do it in draw for thread safety reasons */
    update_status_progress();

    /* offline render, redraw if timeout passed */
    if (time_dt() - last_redraw_time > 1.0) {
      b_engine.flag |= blender::RE_ENGINE_DO_DRAW;
      last_redraw_time = time_dt();
    }
  }
  else {
    /* tell blender that we want to redraw */
    b_engine.flag |= blender::RE_ENGINE_DO_DRAW;
  }
}

void BlenderSession::test_cancel()
{
  /* test if we need to cancel rendering */
  if (background) {
    if (RE_engine_test_break(&b_engine)) {
      session->progress.set_cancel("Cancelled");
    }
  }
}

void BlenderSession::free_blender_memory_if_possible()
{
  if (!background) {
    /* During interactive render we can not free anything: attempts to save
     * memory would cause things to be allocated and evaluated for every
     * updated sample.
     */
    return;
  }
  RE_engine_free_blender_memory(&b_engine);
}

void BlenderSession::ensure_display_driver_if_needed()
{
  if (display_driver_) {
    /* Driver is already created. */
    return;
  }

  if (headless) {
    /* No display needed for headless. */
    return;
  }

  if ((b_engine.flag & blender::RE_ENGINE_PREVIEW) != 0) {
    /* TODO(sergey): Investigate whether DisplayDriver can be used for the preview as well. */
    return;
  }

  unique_ptr<BlenderDisplayDriver> display_driver = make_unique<BlenderDisplayDriver>(
      b_engine, *b_scene, b_rv3d, background);
  display_driver_ = display_driver.get();
  session->set_display_driver(std::move(display_driver));
}

CCL_NAMESPACE_END
