/* SPDX-FileCopyrightText: 2026 Blender Authors
 *
 * SPDX-License-Identifier: GPL-2.0-or-later */

#include "node_shader_util.hh"

#include "NOD_shader.h"

namespace blender {

namespace nodes::node_shader_atmosphere_volume_cc {

static void node_declare(NodeDeclarationBuilder &b)
{
  b.add_input<decl::Float>("Density"_ustr)
      .default_value(0.0f)
      .min(0.0f)
      .max(1000.0f)
      .description("Uniform atmosphere scattering density");
  b.add_input<decl::Color>("Color"_ustr)
      .default_value({1.0f, 1.0f, 1.0f, 1.0f})
      .description("Tint of light scattered by the atmosphere");
  b.add_input<decl::Float>("Attenuation"_ustr)
      .default_value(0.0f)
      .min(0.0f)
      .max(1000.0f)
      .description("Extra absorption strength per unit distance");
  b.add_input<decl::Color>("Attenuation Color"_ustr)
      .default_value({1.0f, 1.0f, 1.0f, 1.0f})
      .description("Absorption tint; white means no extra color absorption");
  b.add_input<decl::Float>("Anisotropy"_ustr)
      .default_value(0.0f)
      .min(-1.0f)
      .max(1.0f)
      .description(
          "Henyey-Greenstein scattering directionality; zero is isotropic, positive values "
          "scatter forward and negative values scatter backward");
  b.add_input<decl::Float>("Diameter"_ustr)
      .default_value(20.0f)
      .min(0.0f)
      .max(50.0f)
      .description("Reserved for a future optional Mie phase; unused by the basic HG model")
      .available(false);
  /* Retain the saved inputs for the original renderer and deterministic comparison. */
  b.add_input<decl::Int>("Max Samples"_ustr, "Samples"_ustr)
      .default_value(NODE_ATMOSPHERE_VOLUME_SAMPLES_DEFAULT)
      .min(NODE_ATMOSPHERE_VOLUME_SAMPLES_MIN)
      .max(NODE_ATMOSPHERE_VOLUME_SAMPLES_MAX)
      .description("Maximum Atmosphere items contributed by completed camera samples")
      .available(false);
  b.add_input<decl::Float>("Error Tolerance"_ustr)
      .default_value(NODE_ATMOSPHERE_VOLUME_ERROR_TOLERANCE_DEFAULT)
      .min(NODE_ATMOSPHERE_VOLUME_ERROR_TOLERANCE_MIN)
      .max(NODE_ATMOSPHERE_VOLUME_ERROR_TOLERANCE_MAX)
      .subtype(PROP_FACTOR)
      .description(
          "Relative error requested from deterministic light-field construction; this controls "
          "accuracy, not a fixed integration-node limit")
      .available(false);
  b.add_input<decl::Int>("Samples per Light"_ustr)
      .default_value(NODE_ATMOSPHERE_VOLUME_SAMPLES_PER_LIGHT_DEFAULT)
      .min(NODE_ATMOSPHERE_VOLUME_SAMPLES_PER_LIGHT_MIN)
      .max(NODE_ATMOSPHERE_VOLUME_SAMPLES_PER_LIGHT_MAX)
      .description("Atmosphere samples per contributing light for each camera sample");
  b.add_input<decl::Float>("Camera"_ustr)
      .default_value(1.0f)
      .min(0.0f)
      .max(1.0f)
      .subtype(PROP_FACTOR)
      .description("Camera-visible atmosphere contribution");

  b.add_output<decl::Shader>("Atmosphere"_ustr).translation_context(BLT_I18NCONTEXT_ID_ID);
}

}  // namespace nodes::node_shader_atmosphere_volume_cc

/* node type definition */
void register_node_type_sh_atmosphere_volume()
{
  namespace file_ns = nodes::node_shader_atmosphere_volume_cc;

  static bke::bNodeType ntype;

  sh_node_type_base(&ntype, "ShaderNodeAtmosphereVolume"_ustr, SH_NODE_ATMOSPHERE_VOLUME);
  ntype.ui_name = "Atmosphere Volume";
  ntype.ui_description = "Add a uniform camera-visible atmosphere to the World";
  ntype.enum_name_legacy = "ATMOSPHERE_VOLUME";
  ntype.nclass = NODE_CLASS_SHADER;
  ntype.declare = file_ns::node_declare;
  ntype.gather_link_search_ops = search_link_ops_for_shader_bsdf_node;
  ntype.add_ui_poll = world_shader_nodes_poll;
  ntype.default_width = bke::NodeWidth::_200;

  bke::node_register_type(ntype);
}

}  // namespace blender
