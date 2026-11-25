/* SPDX-FileCopyrightText: 2026 Blender Authors
 *
 * SPDX-License-Identifier: Apache-2.0 */

#pragma once

CCL_NAMESPACE_BEGIN

/* The Blender socket remains the serialized authority for the per-light budget. */
struct AtmosphereVolumeLightSampleContract {
  static constexpr int default_value = 1;
  static constexpr int minimum = 1;
  static constexpr int maximum = 64;

  static constexpr int clamp(const int value)
  {
    return (value < minimum) ? minimum : ((value > maximum) ? maximum : value);
  }
};

/* Dimensionless relative error requested from deterministic light-field construction. This is a
 * quality contract, not an integration-work budget: builders remain error-driven and uncapped. */
struct AtmosphereVolumeErrorToleranceContract {
  static constexpr float default_value = 0.01f;
  static constexpr float minimum = 0.0001f;
  static constexpr float maximum = 0.1f;

  static constexpr float clamp(const float value)
  {
    return (value < minimum) ? minimum : ((value > maximum) ? maximum : value);
  }
};

CCL_NAMESPACE_END
