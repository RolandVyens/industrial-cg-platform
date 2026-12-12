/* SPDX-FileCopyrightText: 2026 Blender Authors
 *
 * SPDX-License-Identifier: Apache-2.0 */

#pragma once

CCL_NAMESPACE_BEGIN

/* Mirrored by the Blender node's uniform sampling property. */
struct AtmosphereVolumeLightSampleContract {
  static constexpr int default_value = 8;
  static constexpr int minimum = 1;
  static constexpr int maximum = 64;

  static constexpr int clamp(const int value)
  {
    return (value < minimum) ? minimum : ((value > maximum) ? maximum : value);
  }
};

CCL_NAMESPACE_END
