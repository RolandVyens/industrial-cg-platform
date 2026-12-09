/* SPDX-FileCopyrightText: 2011-2022 Blender Foundation
 *
 * SPDX-License-Identifier: Apache-2.0 */

#include "util/transform.h"

#include "util/projection.h"
#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <limits>

#include "util/boundbox.h"
#include "util/math.h"

CCL_NAMESPACE_BEGIN

/* Transform Inverse */

Transform transform_transposed_inverse(const Transform &tfm)
{
  const ProjectionTransform iprojection(transform_inverse(tfm));
  return projection_to_transform(projection_transpose(iprojection));
}

/* Motion Transform */

float4 transform_to_quat(const Transform &tfm)
{
  const double trace = (double)(tfm[0][0] + tfm[1][1] + tfm[2][2]);
  float4 qt;

  if (trace > 0.0) {
    double s = sqrt(trace + 1.0);

    qt.w = (float)(s / 2.0);
    s = 0.5 / s;

    qt.x = (float)((double)(tfm[2][1] - tfm[1][2]) * s);
    qt.y = (float)((double)(tfm[0][2] - tfm[2][0]) * s);
    qt.z = (float)((double)(tfm[1][0] - tfm[0][1]) * s);
  }
  else {
    int i = 0;

    if (tfm[1][1] > tfm[i][i]) {
      i = 1;
    }
    if (tfm[2][2] > tfm[i][i]) {
      i = 2;
    }

    const int j = (i + 1) % 3;
    const int k = (j + 1) % 3;

    double s = sqrt((double)(tfm[i][i] - (tfm[j][j] + tfm[k][k])) + 1.0);

    double q[3];
    q[i] = s * 0.5;
    if (s != 0.0) {
      s = 0.5 / s;
    }

    const double w = (double)(tfm[k][j] - tfm[j][k]) * s;
    q[j] = (double)(tfm[j][i] + tfm[i][j]) * s;
    q[k] = (double)(tfm[k][i] + tfm[i][k]) * s;

    qt.x = (float)q[0];
    qt.y = (float)q[1];
    qt.z = (float)q[2];
    qt.w = (float)w;
  }

  return qt;
}

static bool transform_decompose(DecomposedTransform *decomp, const Transform *tfm)
{
  /* extract translation */
  decomp->y = make_float4(tfm->x.w, tfm->y.w, tfm->z.w, 0.0f);

  /* extract rotation */
  Transform M = *tfm;
  M.x.w = 0.0f;
  M.y.w = 0.0f;
  M.z.w = 0.0f;

#if 0
  Transform R = M;
  float norm;
  int iteration = 0;

  do {
    Transform Rnext;
    Transform Rit = transform_transposed_inverse(R);

    for (int i = 0; i < 3; i++) {
      for (int j = 0; j < 4; j++) {
        Rnext[i][j] = 0.5f * (R[i][j] + Rit[i][j]);
      }
    }

    norm = 0.0f;
    for (int i = 0; i < 3; i++) {
      norm = max(norm,
                 fabsf(R[i][0] - Rnext[i][0]) + fabsf(R[i][1] - Rnext[i][1]) +
                     fabsf(R[i][2] - Rnext[i][2]));
    }

    R = Rnext;
    iteration++;
  } while (iteration < 100 && norm > 1e-4f);

  if (transform_negative_scale(R)) {
    R = R * transform_scale(-1.0f, -1.0f, -1.0f);
  }

  decomp->x = transform_to_quat(R);

  /* extract scale and pack it */
  Transform scale = transform_inverse(R) * M;
  decomp->y.w = scale.x.x;
  decomp->z = make_float4(scale.x.y, scale.x.z, scale.y.x, scale.y.y);
  decomp->w = make_float4(scale.y.z, scale.z.x, scale.z.y, scale.z.z);
#else
  float3 colx = transform_get_column(&M, 0);
  float3 coly = transform_get_column(&M, 1);
  float3 colz = transform_get_column(&M, 2);

  /* extract scale and shear first */
  float3 scale;
  float3 shear;
  scale.x = len(colx);
  colx = safe_divide(colx, scale.x);
  shear.z = dot(colx, coly);
  coly -= shear.z * colx;
  scale.y = len(coly);
  coly = safe_divide(coly, scale.y);
  shear.y = dot(colx, colz);
  colz -= shear.y * colx;
  shear.x = dot(coly, colz);
  colz -= shear.x * coly;
  scale.z = len(colz);
  colz = safe_divide(colz, scale.z);

  transform_set_column(&M, 0, colx);
  transform_set_column(&M, 1, coly);
  transform_set_column(&M, 2, colz);

  if (transform_negative_scale(M)) {
    scale *= -1.0f;
    shear *= -1.0f;
    M = M * transform_scale(-1.0f, -1.0f, -1.0f);
  }

  decomp->x = transform_to_quat(M);

  decomp->y.w = scale.x;
  decomp->z = make_float4(shear.z, shear.y, 0.0f, scale.y);
  decomp->w = make_float4(shear.x, 0.0f, 0.0f, scale.z);
  const double tolerance = 32.0 * FLT_EPSILON / (1.0 - 32.0 * FLT_EPSILON);
  if (scale.x == 0.0f || scale.y == 0.0f || scale.z == 0.0f ||
      !transform_decomposed_isfinite_safe(decomp))
  {
    return false;
  }
  const float3 basis[3] = {colx, coly, colz};
  for (int i = 0; i < 3; ++i) {
    for (int j = 0; j < 3; ++j) {
      const double value = double(basis[i].x) * basis[j].x + double(basis[i].y) * basis[j].y +
                           double(basis[i].z) * basis[j].z;
      if (std::fabs(value - (i == j ? 1.0 : 0.0)) > tolerance) {
        return false;
      }
    }
  }
  const float4 q = decomp->x;
  return std::fabs(double(q.x) * q.x + double(q.y) * q.y + double(q.z) * q.z + double(q.w) * q.w -
                   1.0) <= tolerance;
#endif
}

namespace motion_detail {

/* Small Host-only matrices: no inverse, rank epsilon, dynamic allocation or device work. */
struct Vec {
  double v[3] = {};
  double &operator[](int i)
  {
    return v[i];
  }
  double operator[](int i) const
  {
    return v[i];
  }
};
struct Mat {
  double v[3][3] = {};
  double *operator[](int i)
  {
    return v[i];
  }
  const double *operator[](int i) const
  {
    return v[i];
  }
};
static Vec operator*(const Vec &a, const double b)
{
  return {{a[0] * b, a[1] * b, a[2] * b}};
}
static double dot(const Vec &a, const Vec &b)
{
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}
static Vec cross(const Vec &a, const Vec &b)
{
  return {{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}};
}
static bool unit(Vec &a)
{
  const double n = std::sqrt(dot(a, a));
  if (!(n > 0.0) || !std::isfinite(n)) {
    return false;
  }
  a = a * (1.0 / n);
  return true;
}
static Vec column(const Mat &a, const int i)
{
  return {{a[0][i], a[1][i], a[2][i]}};
}
static Mat columns(const Vec &x, const Vec &y, const Vec &z)
{
  Mat r;
  for (int i = 0; i < 3; ++i) {
    r[i][0] = x[i];
    r[i][1] = y[i];
    r[i][2] = z[i];
  }
  return r;
}
static Mat identity()
{
  Mat r;
  for (int i = 0; i < 3; ++i)
    r[i][i] = 1.0;
  return r;
}
static Mat matrix(const Transform &t)
{
  Mat a;
  for (int i = 0; i < 3; ++i) {
    for (int j = 0; j < 3; ++j)
      a[i][j] = t[i][j];
  }
  return a;
}
static Mat product(const Mat &a, const Mat &b)
{
  Mat r;
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 3; ++j)
      for (int k = 0; k < 3; ++k)
        r[i][j] += a[i][k] * b[k][j];
  return r;
}
static Mat transpose_product(const Mat &a, const Mat &b)
{
  Mat r;
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 3; ++j)
      for (int k = 0; k < 3; ++k)
        r[i][j] += a[k][i] * b[k][j];
  return r;
}
static Mat rotation(const float4 q)
{
  const double norm = std::sqrt(double(q.x) * q.x + double(q.y) * q.y + double(q.z) * q.z +
                                double(q.w) * q.w);
  if (!(norm > 0.0) || !std::isfinite(norm))
    return identity();
  const double x = q.x / norm, y = q.y / norm, z = q.z / norm, w = q.w / norm;
  Mat r;
  r[0][0] = 1 - 2 * (y * y + z * z);
  r[0][1] = 2 * (x * y - z * w);
  r[0][2] = 2 * (x * z + y * w);
  r[1][0] = 2 * (x * y + z * w);
  r[1][1] = 1 - 2 * (x * x + z * z);
  r[1][2] = 2 * (y * z - x * w);
  r[2][0] = 2 * (x * z - y * w);
  r[2][1] = 2 * (y * z + x * w);
  r[2][2] = 1 - 2 * (x * x + y * y);
  return r;
}
static bool quaternion(const Mat &r, float4 &q)
{
  Transform t = transform_identity();
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 3; ++j)
      t[i][j] = float(r[i][j]);
  q = normalize(transform_to_quat(t));
  return isfinite_safe(q);
}
static Mat transport(const Mat &reference, const int axis, const Vec &direction)
{
  const Vec origin = column(reference, axis);
  Vec n = cross(origin, direction);
  const double sine = std::sqrt(dot(n, n));
  const double cosine = std::clamp(dot(origin, direction), -1.0, 1.0);
  double angle;
  if (sine > 0.0) {
    n = n * (1.0 / sine);
    angle = std::atan2(sine, cosine);
  }
  else if (cosine < 0.0) {
    n = column(reference, (axis + 1) % 3);
    angle = 3.14159265358979323846;
  }
  else
    return reference;
  Mat k;
  k[0][1] = -n[2];
  k[0][2] = n[1];
  k[1][0] = n[2];
  k[1][2] = -n[0];
  k[2][0] = -n[1];
  k[2][1] = n[0];
  const Mat kk = product(k, k);
  Mat turn = identity();
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 3; ++j)
      turn[i][j] += std::sin(angle) * k[i][j] + (1 - std::cos(angle)) * kk[i][j];
  return product(turn, reference);
}
static bool observable_frame(const Mat &a, const Mat &reference, Mat &r)
{
  Vec x = column(a, 0), y = column(a, 1), z = column(a, 2);
  const bool have_x = dot(x, x) > 0, have_y = dot(y, y) > 0, have_z = dot(z, z) > 0;
  if (!have_x) {
    if (have_y) {
      x = cross(y, z);
      unit(y);
      r = unit(x) ? columns(x, y, cross(x, y)) : transport(reference, 1, y);
    }
    else if (have_z) {
      unit(z);
      r = transport(reference, 2, z);
    }
    else
      r = reference;
  }
  else if (!have_y) {
    y = cross(z, x);
    unit(x);
    r = unit(y) ? columns(x, y, cross(x, y)) : transport(reference, 0, x);
  }
  else if (!have_z) {
    z = cross(x, y);
    unit(x);
    r = unit(z) ? columns(x, cross(z, x), z) : transport(reference, 0, x);
  }
  else
    return false;
  return true;
}
static bool upper_projection(const Mat &a, const Mat &r, Mat &s)
{
  s = transpose_product(r, a);
  double scale = 0;
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 3; ++j)
      scale = std::max(scale, std::abs(a[i][j]));
  const double gamma = 64.0 * FLT_EPSILON / (1.0 - 64.0 * FLT_EPSILON);
  const double bound = gamma * scale + 32.0 * std::numeric_limits<float>::denorm_min();
  for (int i = 1; i < 3; ++i)
    for (int j = 0; j < i; ++j) {
      if (std::abs(s[i][j]) > bound)
        return false;
      s[i][j] = 0;
    }
  return true;
}
static void qr(const Mat &a, const Mat &reference, Mat &r, Mat &s)
{
  s = transpose_product(reference, a);
  Mat q = identity();
  int parity = 1;
  for (int k = 0; k < 2; ++k) {
    Vec v;
    for (int i = k; i < 3; ++i)
      v[i] = s[i][k];
    const double n = std::sqrt(dot(v, v));
    if (n == 0)
      continue;
    v[k] += std::copysign(n, v[k]);
    unit(v);
    for (int j = k; j < 3; ++j) {
      double d = 0;
      for (int i = k; i < 3; ++i)
        d += v[i] * s[i][j];
      for (int i = k; i < 3; ++i)
        s[i][j] -= 2 * v[i] * d;
    }
    for (int i = 0; i < 3; ++i) {
      double d = 0;
      for (int j = k; j < 3; ++j)
        d += q[i][j] * v[j];
      for (int j = k; j < 3; ++j)
        q[i][j] -= 2 * d * v[j];
    }
    for (int i = k + 1; i < 3; ++i)
      s[i][k] = 0;
    parity = -parity;
  }
  int chosen = 0;
  double best = -std::numeric_limits<double>::infinity();
  for (int mask = 0; mask < 8; ++mask) {
    int sign[3], determinant = 1;
    double score = 0;
    for (int j = 0; j < 3; ++j) {
      sign[j] = (mask & (1 << (2 - j))) ? -1 : 1;
      determinant *= sign[j];
      score += q[j][j] * sign[j];
    }
    if (determinant == parity && score > best) {
      best = score;
      chosen = mask;
    }
  }
  for (int j = 0; j < 3; ++j) {
    const int sign = (chosen & (1 << (2 - j))) ? -1 : 1;
    for (int i = 0; i < 3; ++i) {
      q[i][j] *= sign;
      s[j][i] *= sign;
    }
  }
  r = product(reference, q);
}
static float4 reference_rotation(const DecomposedTransform *decomp,
                                 const int left,
                                 const int right,
                                 const size_t index)
{
  if (left < 0 && right < 0)
    return make_float4(0, 0, 0, 1);
  if (left < 0)
    return normalize(decomp[right].x);
  if (right < 0)
    return normalize(decomp[left].x);
  float4 a = normalize(decomp[left].x), b = normalize(decomp[right].x);
  if (ccl::dot(a, b) < 0)
    b = -b;
  return quat_interpolate(a, b, float(index - left) / float(right - left));
}
static void clear(DecomposedTransform *decomp, const size_t size)
{
  for (size_t i = 0; i < size; ++i) {
    decomp[i].x = make_float4(0, 0, 0, 1);
    decomp[i].y = decomp[i].z = decomp[i].w = zero_float4();
  }
}
}  // namespace motion_detail

bool transform_motion_decompose(DecomposedTransform *decomp,
                                const Transform *motion,
                                const size_t size,
                                const float3 pivot)
{
  using namespace motion_detail;
  static_assert(sizeof(DecomposedTransform) == 64);
  auto fail = [&]() {
    clear(decomp, size);
    return false;
  };
  if (size > TRANSFORM_MAX_MOTION_STEPS || !isfinite_safe(pivot))
    return fail();
  std::array<bool, TRANSFORM_MAX_MOTION_STEPS> reliable;
  std::array<int, TRANSFORM_MAX_MOTION_STEPS> anchors;
  size_t count = 0;
  for (size_t i = 0; i < size; ++i) {
    if (!transform_isfinite_safe(const_cast<Transform *>(motion + i)))
      return fail();
    reliable[i] = transform_decompose(decomp + i, motion + i);
    if (reliable[i])
      anchors[count++] = int(i);
  }
  size_t cursor = 0;
  int left = -1;
  for (size_t i = 0; i < size; ++i) {
    while (cursor < count && anchors[cursor] < int(i))
      left = anchors[cursor++];
    if (reliable[i])
      continue;
    const int right = cursor < count ? anchors[cursor] : -1;
    const Mat reference = rotation(reference_rotation(decomp, left, right, i));
    const Mat a = matrix(motion[i]);
    const Mat previous = i ? rotation(decomp[i - 1].x) : reference;
    Mat r, upper;
    const bool empty = is_zero(make_float3(motion[i].x)) && is_zero(make_float3(motion[i].y)) &&
                       is_zero(make_float3(motion[i].z));
    if (!observable_frame(a, empty ? reference : previous, r) || !upper_projection(a, r, upper))
      qr(a, reference, r, upper);
    if (!quaternion(r, decomp[i].x))
      return fail();
    decomp[i].y.w = float(upper[0][0]);
    decomp[i].z = make_float4(float(upper[0][1]), float(upper[0][2]), 0, float(upper[1][1]));
    decomp[i].w = make_float4(float(upper[1][2]), 0, 0, float(upper[2][2]));
    if (!transform_decomposed_isfinite_safe(decomp + i))
      return fail();
  }
  for (size_t i = 0; i < size; ++i) {
    DecomposedTransform &d = decomp[i];
    if (i && ccl::dot(decomp[i - 1].x, d.x) < 0)
      d.x = -d.x;
    if (!is_zero(pivot)) {
      for (int row = 0; row < 3; ++row) {
        double p = motion[i][row].w;
        for (int col = 0; col < 3; ++col)
          p += double(motion[i][row][col]) * pivot[col];
        d.y[row] = float(p);
      }
      d.z.z = float(
          -(double(d.y.w) * pivot.x + double(d.z.x) * pivot.y + double(d.z.y) * pivot.z));
      d.w.y = float(-(double(d.z.w) * pivot.y + double(d.w.x) * pivot.z));
      d.w.z = float(-double(d.w.w) * pivot.z);
      if (!transform_decomposed_isfinite_safe(&d))
        return fail();
    }
  }
  return true;
}

bool transform_motion_sun(float4 *quaternions,
                          const Transform *motion,
                          const size_t size,
                          float3 &direction)
{
  using namespace motion_detail;
  auto fail = [&]() {
    for (size_t i = 0; i < size; ++i)
      quaternions[i] = make_float4(0, 0, 0, 1);
    direction = make_float3(0, 0, -1);
    return false;
  };
  if (size == 0 || size > TRANSFORM_MAX_MOTION_STEPS)
    return fail();
  Mat previous = identity();
  std::array<bool, TRANSFORM_MAX_MOTION_STEPS> valid;
  std::array<int, TRANSFORM_MAX_MOTION_STEPS> anchors;
  size_t count = 0;
  for (size_t i = 0; i < size; ++i) {
    if (!transform_isfinite_safe(const_cast<Transform *>(motion + i)))
      return fail();
    const Mat a = matrix(motion[i]);
    Vec x = column(a, 0), y = column(a, 1), z = column(a, 2);
    Mat frame;
    valid[i] = dot(x, x) > 0 || dot(y, y) > 0 || dot(z, z) > 0;
    if (unit(z)) {
      y = cross(column(a, 2), x);
      if (unit(y))
        frame = columns(cross(y, z), y, z);
      else {
        x = cross(column(a, 1), column(a, 2));
        if (unit(x))
          frame = columns(x, cross(z, x), z);
        else
          frame = transport(previous, 2, z);
      }
    }
    else if (!observable_frame(a, previous, frame))
      frame = previous;
    if (!quaternion(frame, quaternions[i]))
      return fail();
    if (valid[i]) {
      anchors[count++] = int(i);
      previous = frame;
    }
  }
  size_t cursor = 0;
  int left = -1;
  for (size_t i = 0; i < size; ++i) {
    while (cursor < count && anchors[cursor] < int(i))
      left = anchors[cursor++];
    if (valid[i])
      continue;
    const int right = cursor < count ? anchors[cursor] : -1;
    if (left < 0 && right < 0)
      quaternions[i] = make_float4(0, 0, 0, 1);
    else if (left < 0 || right < 0)
      quaternions[i] = quaternions[left < 0 ? right : left];
    else {
      float4 a = quaternions[left], b = quaternions[right];
      if (ccl::dot(a, b) < 0)
        b = -b;
      quaternions[i] = quat_interpolate(a, b, float(int(i) - left) / float(right - left));
    }
  }
  for (size_t i = 1; i < size; ++i) {
    if (ccl::dot(quaternions[i - 1], quaternions[i]) < 0)
      quaternions[i] = -quaternions[i];
  }
  const float4 center = quaternions[size / 2];
  const Mat base = rotation(center);
  const Vec z = column(base, 2);
  direction = make_float3(float(-z[0]), float(-z[1]), float(-z[2]));
  const float4 inverse = make_float4(-center.x, -center.y, -center.z, center.w);
  for (size_t i = 0; i < size; ++i) {
    const float4 q = quaternions[i];
    const float3 v = center.w * make_float3(q) + q.w * make_float3(inverse) +
                     ccl::cross(make_float3(q), make_float3(inverse));
    quaternions[i] = normalize(
        make_float4(v, q.w * inverse.w - ccl::dot(make_float3(q), make_float3(inverse))));
  }
  /* Keep the exact center identity as the sign anchor. Overwriting it after a
   * left-to-right match can undo that match near a half turn. */
  const size_t middle = size / 2;
  quaternions[middle] = make_float4(0, 0, 0, 1);
  for (size_t i = middle; i > 0; --i) {
    if (ccl::dot(quaternions[i], quaternions[i - 1]) < 0)
      quaternions[i - 1] = -quaternions[i - 1];
  }
  for (size_t i = middle + 1; i < size; ++i) {
    if (ccl::dot(quaternions[i - 1], quaternions[i]) < 0)
      quaternions[i] = -quaternions[i];
  }
  return true;
}

Transform transform_from_viewplane(const BoundBox2D &viewplane)
{
  return transform_scale(1.0f / (viewplane.right - viewplane.left),
                         1.0f / (viewplane.top - viewplane.bottom),
                         1.0f) *
         transform_translate(-viewplane.left, -viewplane.bottom, 0.0f);
}

CCL_NAMESPACE_END
