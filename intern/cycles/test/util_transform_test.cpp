/* SPDX-FileCopyrightText: 2011-2022 Blender Foundation
 *
 * SPDX-License-Identifier: Apache-2.0 */

#include <gtest/gtest.h>

#include <array>
#include <limits>
#include <random>

#include "util/transform.h"
#include <vector>

CCL_NAMESPACE_BEGIN

TEST(transform_motion_decompose, Degenerated)
{
  // Simple case: single degenerated matrix.
  {
    std::vector<Transform> motion = {transform_scale(0.0f, 0.0f, 0.0f)};
    std::vector<DecomposedTransform> decomp(motion.size());
    ASSERT_TRUE(transform_motion_decompose(decomp.data(), motion.data(), motion.size()));
    EXPECT_TRUE(transform_decomposed_isfinite_safe(decomp.data()));
  }

  // Copy from previous to current.
  {
    std::vector<Transform> motion = {transform_rotate(M_PI_4_F, one_float3()),
                                     transform_scale(0.0f, 0.0f, 0.0f)};
    std::vector<DecomposedTransform> decomp(motion.size());
    ASSERT_TRUE(transform_motion_decompose(decomp.data(), motion.data(), motion.size()));
    EXPECT_NEAR(len(decomp[1].x - decomp[0].x), 0.0f, 1e-6f);
  }

  // Copy from next to current.
  {
    std::vector<Transform> motion = {transform_scale(0.0f, 0.0f, 0.0f),
                                     transform_rotate(M_PI_4_F, one_float3())};
    std::vector<DecomposedTransform> decomp(motion.size());
    ASSERT_TRUE(transform_motion_decompose(decomp.data(), motion.data(), motion.size()));
    EXPECT_NEAR(len(decomp[0].x - decomp[1].x), 0.0f, 1e-6f);
  }
}

namespace {
void expect_matrix_near(const Transform &actual, const Transform &expected)
{
  for (int row = 0; row < 3; ++row) {
    for (int col = 0; col < 4; ++col) {
      const float budget = 96.0f * FLT_EPSILON * fmaxf(1.0f, fabsf(expected[row][col]));
      EXPECT_NEAR(actual[row][col], expected[row][col], budget) << row << "," << col;
    }
  }
}
float3 rotated_axis(const float4 q, const float3 axis)
{
  DecomposedTransform d = {};
  d.x = q;
  d.y.w = d.z.w = d.w.w = 1.0f;
  Transform tfm;
  transform_compose(&tfm, &d);
  return transform_direction(&tfm, axis);
}
}  // namespace

TEST(transform_motion_decompose, MirrorShearAndPivotRoundTrip)
{
  std::mt19937 random(3719);
  std::uniform_real_distribution<float> value(-2.0f, 2.0f);
  for (int test = 0; test < 512; ++test) {
    Transform shear = transform_identity();
    shear.x.y = value(random);
    shear.x.z = value(random);
    shear.y.z = value(random);
    const Transform input = transform_translate(value(random), value(random), value(random)) *
                            transform_rotate(value(random), make_float3(1, 2, 3)) * shear *
                            transform_scale(-0.5f - fabsf(value(random)), 1.0f, 2.0f);
    const float3 pivot = make_float3(0.5f, -0.25f, 0.75f);
    DecomposedTransform key;
    ASSERT_TRUE(transform_motion_decompose(&key, &input, 1, pivot));
    Transform output;
    transform_compose(&output, &key);
    expect_matrix_near(output, input);
  }
}

TEST(transform_motion_decompose, ObservableRankTwoRotation)
{
  for (int missing = 0; missing < 3; ++missing) {
    for (const bool linear_quaternion : {false, true}) {
      float3 scale = one_float3();
      scale[missing] = 0;
      std::array<Transform, 3> motion;
      std::array<DecomposedTransform, 3> keys;
      for (int i = 0; i < 3; ++i) {
        motion[i] = transform_rotate(float(i) * M_PI_4_F, make_float3(0, 1, 0)) *
                    transform_scale(scale);
      }
      ASSERT_TRUE(transform_motion_decompose(keys.data(), motion.data(), keys.size()));
      for (int i = 0; i < 3; ++i) {
        Transform tfm;
        transform_compose(&tfm, &keys[i]);
        expect_matrix_near(tfm, motion[i]);
      }
      for (int sample = 0; sample <= 16; ++sample) {
        const float time = sample / 16.0f;
        Transform actual;
        transform_motion_array_interpolate(
            &actual, keys.data(), keys.size(), time, linear_quaternion);
        /* SLERP follows constant angular speed; NLERP follows the same arc with
         * a distinct parameterization, so compare observable lengths there. */
        for (int axis = 0; axis < 3; ++axis) {
          EXPECT_NEAR(len(transform_get_column(&actual, axis)), scale[axis], 2e-6f);
        }
        if (!linear_quaternion) {
          expect_matrix_near(actual,
                             transform_rotate(time * M_PI_2_F, make_float3(0, 1, 0)) *
                                 transform_scale(scale));
        }
      }
    }
  }
}

TEST(transform_motion_decompose, RankTwoHalfTurnDoesNotCollapse)
{
  for (int missing = 0; missing < 3; ++missing) {
    float3 scale = one_float3();
    scale[missing] = 0;
    const std::array<Transform, 2> motion = {transform_scale(scale),
                                             transform_rotate(M_PI_F, make_float3(0, 1, 0)) *
                                                 transform_scale(scale)};
    std::array<DecomposedTransform, 2> keys;
    ASSERT_TRUE(transform_motion_decompose(keys.data(), motion.data(), motion.size()));
    for (const bool linear : {false, true}) {
      Transform middle;
      transform_motion_array_interpolate(&middle, keys.data(), keys.size(), 0.5f, linear);
      for (int axis = 0; axis < 3; ++axis) {
        EXPECT_NEAR(len(transform_get_column(&middle, axis)), scale[axis], 2e-6f);
      }
    }
  }
}

TEST(transform_motion_decompose, PivotArc)
{
  const float3 offset = make_float3(2, 0, 0);
  std::array<Transform, 3> motion;
  std::array<DecomposedTransform, 3> keys;
  for (int i = 0; i < 3; ++i) {
    motion[i] = transform_rotate(i * M_PI_4_F, make_float3(0, 0, 1)) * transform_translate(offset);
  }
  ASSERT_TRUE(transform_motion_decompose(keys.data(), motion.data(), keys.size(), -offset));
  Transform tfm;
  transform_motion_array_interpolate(&tfm, keys.data(), keys.size(), 0.25f);
  expect_matrix_near(
      tfm, transform_rotate(M_PI_F / 8, make_float3(0, 0, 1)) * transform_translate(offset));
  EXPECT_NEAR(len(transform_get_translation(&tfm)), 2.0f, 1e-6f);
}

TEST(transform_motion_decompose, InvalidInputIsFiniteAndReported)
{
  for (const float bad :
       {std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()})
  {
    Transform input = transform_identity();
    input.x.x = bad;
    DecomposedTransform key;
    EXPECT_FALSE(transform_motion_decompose(&key, &input, 1));
    EXPECT_TRUE(transform_decomposed_isfinite_safe(&key));
  }
  const Transform input = transform_scale(FLT_MAX, 1, 1);
  DecomposedTransform key;
  EXPECT_FALSE(transform_motion_decompose(&key, &input, 1, make_float3(2, 0, 0)));
  EXPECT_TRUE(transform_decomposed_isfinite_safe(&key));
}

TEST(transform_motion_sun, ObservableDirectionAndRelativeCenter)
{
  for (const float3 scale :
       {make_float3(0, 1, 1), make_float3(0, 0, 1), make_float3(1, 0, 1), make_float3(1, 1, -1)})
  {
    std::array<Transform, 3> motion;
    std::array<float4, 3> rotation;
    for (int i = 0; i < 3; ++i) {
      motion[i] = transform_rotate(i * M_PI_4_F, make_float3(0, 1, 0)) * transform_scale(scale);
    }
    float3 direction;
    ASSERT_TRUE(transform_motion_sun(rotation.data(), motion.data(), motion.size(), direction));
    EXPECT_EQ(rotation[1], make_float4(0, 0, 0, 1));
    for (int i = 0; i < 3; ++i) {
      const float3 expected = -normalize(transform_get_column(&motion[i], 2));
      EXPECT_NEAR(len(rotated_axis(rotation[i], direction) - expected), 0.0f, 1e-6f);
    }
  }
}

TEST(transform_motion_sun, PositiveColumnLengthsAndTranslation)
{
  std::array<Transform, 3> motion;
  std::array<float4, 3> rotation;
  const Transform orientation = transform_rotate(0.7f, make_float3(1, 2, 3));
  for (int i = 0; i < 3; ++i) {
    motion[i] = transform_translate(i, 2 * i, -i) * orientation *
                transform_scale(1.0f + i, 0.25f + 2 * i, 2.5f + i);
  }
  float3 direction;
  ASSERT_TRUE(transform_motion_sun(rotation.data(), motion.data(), motion.size(), direction));
  for (const float4 q : rotation) {
    EXPECT_NEAR(len(make_float3(q)), 0.0f, 1e-6f);
    EXPECT_NEAR(q.w, 1.0f, 1e-6f);
  }
}

TEST(transform_motion_sun, UndefinedKeysAndFailure)
{
  std::array<Transform, 3> motion = {transform_scale(0, 0, 0),
                                     transform_rotate(M_PI_4_F, make_float3(0, 1, 0)),
                                     transform_scale(0, 0, 0)};
  std::array<float4, 3> rotation;
  float3 direction;
  ASSERT_TRUE(transform_motion_sun(rotation.data(), motion.data(), motion.size(), direction));
  for (const float4 q : rotation)
    EXPECT_NEAR(len(make_float3(q)), 0, 1e-6f);
  motion[1].z.z = std::numeric_limits<float>::infinity();
  EXPECT_FALSE(transform_motion_sun(rotation.data(), motion.data(), motion.size(), direction));
  for (const float4 q : rotation)
    EXPECT_TRUE(isfinite_safe(q));
}

TEST(transform_motion_sun, NearHalfTurnKeysKeepCenterAndHemisphere)
{
  uint32_t state = 0x592a76c1;
  const auto next = [&]() {
    state = state * 1664525u + 1013904223u;
    return float(state >> 8) * (1.0f / 16777216.0f);
  };
  for (int sample = 0; sample < 2048; ++sample) {
    const float3 base_axis = make_float3(next(), next(), next());
    const float base_angle = next() * M_2PI_F;
    const float3 axis = make_float3(next(), next(), next());
    const float step = sample % 2 ? std::nextafter(M_PI_F, 0.0f) : M_PI_F;
    const Transform base = transform_rotate(base_angle, base_axis);
    std::array<Transform, 5> motion;
    std::array<float4, 5> rotation;
    for (int i = 0; i < 5; ++i)
      motion[i] = base * transform_rotate(i * step, axis);
    float3 direction;
    ASSERT_TRUE(transform_motion_sun(rotation.data(), motion.data(), motion.size(), direction));
    ASSERT_EQ(rotation[2], make_float4(0, 0, 0, 1));
    for (int i = 0; i < 5; ++i) {
      const float3 expected = -normalize(transform_get_column(&motion[i], 2));
      EXPECT_NEAR(len(rotated_axis(rotation[i], direction) - expected), 0.0f, 2e-6f)
          << "sample=" << sample << " key=" << i;
    }
    for (int i = 1; i < 5; ++i) {
      const float adjacent = dot(rotation[i - 1], rotation[i]);
      ASSERT_GE(adjacent, 0.0f) << "sample=" << sample << " pair=" << i;
    }
  }
}

CCL_NAMESPACE_END
