/* SPDX-FileCopyrightText: 2005 Blender Authors
 *
 * SPDX-License-Identifier: GPL-2.0-or-later */

/** \file
 * \ingroup nodes
 */

#pragma once

#include "BKE_node.hh"

namespace blender {

/* Serialized Atmosphere Volume node-socket contract. Cycles validates its mirrored standalone
 * fallback against these values at compile time. */
inline constexpr int NODE_ATMOSPHERE_VOLUME_SAMPLES_DEFAULT = 32;
inline constexpr int NODE_ATMOSPHERE_VOLUME_SAMPLES_MIN = 1;
inline constexpr int NODE_ATMOSPHERE_VOLUME_SAMPLES_MAX = 32;
inline constexpr int NODE_ATMOSPHERE_VOLUME_SAMPLES_PER_LIGHT_DEFAULT = 1;
inline constexpr int NODE_ATMOSPHERE_VOLUME_SAMPLES_PER_LIGHT_MIN = 1;
inline constexpr int NODE_ATMOSPHERE_VOLUME_SAMPLES_PER_LIGHT_MAX = 64;
inline constexpr float NODE_ATMOSPHERE_VOLUME_ERROR_TOLERANCE_DEFAULT = 0.01f;
inline constexpr float NODE_ATMOSPHERE_VOLUME_ERROR_TOLERANCE_MIN = 0.0001f;
inline constexpr float NODE_ATMOSPHERE_VOLUME_ERROR_TOLERANCE_MAX = 0.1f;

extern struct bke::bNodeTreeType *ntreeType_Shader;

void register_node_type_sh_custom_group(bke::bNodeType *ntype);

struct bNodeTreeExec *ntreeShaderBeginExecTree(struct bNodeTree *ntree);
void ntreeShaderEndExecTree(struct bNodeTreeExec *exec);

/**
 * Find an output node of the shader tree.
 *
 * \note it will only return output which is NOT in the group, which isn't how
 * render engines works but it's how the GPU shader compilation works. This we
 * can change in the future and make it a generic function, but for now it stays
 * private here.
 */
struct bNode *ntreeShaderOutputNode(struct bNodeTree *ntree, int target);

/**
 * This one needs to work on a local tree.
 */
void ntreeGPUMaterialNodes(struct bNodeTree *localtree, struct GPUMaterial *mat);

}  // namespace blender
