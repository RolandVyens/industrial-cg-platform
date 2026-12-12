/* SPDX-FileCopyrightText: 2026 Blender Authors
 *
 * SPDX-License-Identifier: GPL-2.0-or-later */

#include "node_shader_util.hh"

#include "node_util.hh"

#include "NOD_shader.h"

#include "UI_interface_layout.hh"
#include "UI_resources.hh"

namespace blender {

namespace nodes::node_shader_atmosphere_volume_cc {

static void node_declare(NodeDeclarationBuilder &b)
{
  b.add_input<decl::Float>("Density"_ustr)
      .default_value(0.0f)
      .min(0.0f)
      .max(1000.0f)
      .description("Scattering density; supports procedural inputs using Geometry Position");
  b.add_input<decl::Color>("Color"_ustr)
      .default_value({1.0f, 1.0f, 1.0f, 1.0f})
      .description("Scattered light tint; supports procedural inputs with explicit coordinates");

  b.add_output<decl::Shader>("Atmosphere"_ustr).translation_context(BLT_I18NCONTEXT_ID_ID);
}

static void node_init(bNodeTree * /*tree*/, bNode *node)
{
  node->storage = MEM_new<NodeShaderAtmosphereVolume>(__func__);
}

static void node_layout(ui::Layout &layout, bContext * /*C*/, PointerRNA *ptr)
{
  layout.prop(ptr, "attenuation", UI_ITEM_NONE, std::nullopt, ICON_NONE);
  layout.prop(ptr, "attenuation_color", UI_ITEM_NONE, std::nullopt, ICON_NONE);
  layout.prop(ptr, "anisotropy", UI_ITEM_NONE, std::nullopt, ICON_NONE);
  layout.prop(ptr, "samples_per_light", UI_ITEM_NONE, std::nullopt, ICON_NONE);
  layout.prop(ptr, "camera_visibility", UI_ITEM_NONE, std::nullopt, ICON_NONE);
}

}  // namespace nodes::node_shader_atmosphere_volume_cc

/* node type definition */
void register_node_type_sh_atmosphere_volume()
{
  namespace file_ns = nodes::node_shader_atmosphere_volume_cc;

  static bke::bNodeType ntype;

  sh_node_type_base(&ntype, "ShaderNodeAtmosphereVolume"_ustr, SH_NODE_ATMOSPHERE_VOLUME);
  ntype.ui_name = "Atmosphere Volume";
  ntype.ui_description =
      "Add a camera-visible atmosphere to the Cycles World. Density and Color support procedural "
      "inputs; texture coordinates can use Geometry Position. Unconnected texture vectors use "
      "their stored value";
  ntype.enum_name_legacy = "ATMOSPHERE_VOLUME";
  ntype.nclass = NODE_CLASS_SHADER;
  ntype.declare = file_ns::node_declare;
  ntype.initfunc = file_ns::node_init;
  ntype.draw_buttons = file_ns::node_layout;
  bke::node_type_storage(
      ntype, "NodeShaderAtmosphereVolume", node_free_standard_storage, node_copy_standard_storage);
  ntype.gather_link_search_ops = search_link_ops_for_shader_bsdf_node;
  ntype.add_ui_poll = world_shader_nodes_poll;
  ntype.default_width = bke::NodeWidth::_200;

  bke::node_register_type(ntype);
}

}  // namespace blender
