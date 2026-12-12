# SPDX-FileCopyrightText: 2011-2022 Blender Foundation
#
# SPDX-License-Identifier: Apache-2.0

if(WITH_GTESTS)
  # Otherwise we get warnings here that we can't fix in external projects
  remove_strict_flags()
endif()

set(INC
  ..
  ../../../extern/json/include
)

set(LIB
  cycles_kernel
  cycles_integrator
  cycles_scene
  cycles_session
  cycles_bvh
  cycles_graph
  cycles_subd
  cycles_device
  cycles_util
)
cycles_external_libraries_append(LIB)

include_directories(${INC})

set(SRC
  session_deep_robustness_test.cpp
  integrator_deep_bounded_cpu_test.cpp
  device_deep_launch_test.cpp
  integrator_adaptive_sampling_test.cpp
  integrator_atmosphere_sun_test.cpp
  integrator_atmosphere_sun_deep_test.cpp
    integrator_atmosphere_simple_deep_test.cpp
  integrator_deep_camera_receipt_test.cpp
  integrator_render_scheduler_test.cpp
  integrator_tile_test.cpp
  kernel_camera_projection_test.cpp
  optix_cache_policy_test.cpp
  render_graph_finalize_test.cpp
  scene_lightgroup_pass_test.cpp
  scene_camera_shutter_test.cpp
  scene_shadow_color_test.cpp
  scene_volume_emission_test.cpp
  session_deep_bounded_merge_test.cpp
  session_deep_camera_sample_set_test.cpp
  session_deep_frame_pipeline_test.cpp
  session_deep_exr_decode_test.cpp
  session_deep_camera_depth_test.cpp
  session_deep_depth_support_test.cpp
  session_deep_homogeneous_curve_test.cpp
  session_deep_native_curve_test.cpp
  session_deep_emission_expression_test.cpp
  session_deep_canonical_encode_test.cpp
  session_deep_volume_profile_test.cpp
  util_aligned_malloc_test.cpp
  util_boundbox_test.cpp
  util_cache_limiter_test.cpp
  util_colorspace_test.cpp
  util_half_test.cpp
  util_ies_test.cpp
  util_math_test.cpp
  util_math_fast_test.cpp
  util_math_float3_test.cpp
  util_math_float4_test.cpp
  util_math_float3x3_test.cpp
  util_math_quaternion_test.cpp
  util_rgbe_test.cpp
  util_md5_test.cpp
  util_path_test.cpp
  util_simd_test.cpp
  util_string_test.cpp
  util_task_limiter_test.cpp
  util_task_test.cpp
  util_time_test.cpp
  util_transform_test.cpp
  light_motion_test.cpp
  util_types_base_test.cpp
  util_types_spherical_harmonics_test.cpp
)

# Reference GPU fixture has a real optional module dependency. Ordinary host
# reference mathematics/ownership tests remain available independently.
if(WITH_CYCLES_DEEP_REFERENCE_GPU)
  list(APPEND SRC session_deep_gpu_frame_test.cpp)
endif()

# Disable AVX tests on macOS. Rosetta has problems running them, and other
# platforms should be enough to verify AVX operations are implemented correctly.
if(NOT APPLE)
  if(CXX_HAS_AVX2)
    list(APPEND SRC
      util_float8_avx2_test.cpp
      util_half_avx2_test.cpp
    )
    set_source_files_properties(util_float8_avx2_test.cpp PROPERTIES COMPILE_FLAGS "${CYCLES_AVX2_F16C_FLAGS}")
    set_source_files_properties(util_half_avx2_test.cpp PROPERTIES COMPILE_FLAGS "${CYCLES_AVX2_F16C_FLAGS}")
  endif()
endif()

if(WITH_GTESTS)
  set(INC_SYS "")
  blender_add_test_suite_executable(cycles "${SRC}" "${INC}" "${INC_SYS}" "${LIB}")
  find_package(Python3 COMPONENTS Interpreter QUIET)
  if(Python3_Interpreter_FOUND)
    add_test(NAME cycles_deep_schema_check
      COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/../kernel/integrator/generate_deep_bounded_schema.py"
        --check
    )
    set_tests_properties(cycles_deep_schema_check PROPERTIES LABELS "cycles;deep;source-contract")
  endif()
endif()
