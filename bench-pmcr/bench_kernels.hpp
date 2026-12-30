#pragma once

#include <cstddef>

struct BenchKernelTable
{
	const char* tier_name;
	bool supports_misaligned_mat4;

	void (*vec3_dot)(float* out_scalar, const float* a_xyz, const float* b_xyz, std::size_t n);
	void (*vec3_normalize)(float* out_xyz, const float* a_xyz, std::size_t n);
	void (*vec3_reflect)(float* out_xyz, const float* i_xyz, const float* n_xyz, std::size_t n);
	void (*mat4_mul)(float* out_m16, const float* a_m16, const float* b_m16, std::size_t n);
	void (*mat4_transform_vec4)(float* out_xyzw, const float* m16, const float* v_xyzw, std::size_t n);
	void (*mat4_inverse)(float* out_m16, const float* a_m16, std::size_t n);
	void (*mat4_rotate_lookat)(
		float* out_m16,
		const float* eye_xyz,
		const float* center_xyz,
		const float* angles,
		const float* axis_xyz,
		std::size_t n);
	void (*vec4_sincos)(float* out_xyzw, const float* a_xyzw, std::size_t n);
	void (*quat_mul_vec3)(
		float* out_xyz,
		const float* qa_xyzw,
		const float* qb_xyzw,
		const float* v_xyz,
		std::size_t n);
	void (*quat_slerp)(
		float* out_xyzw,
		const float* qa_xyzw,
		const float* qb_xyzw,
		const float* t_scalar,
		std::size_t n);
};

extern const BenchKernelTable g_bench_pure;
extern const BenchKernelTable g_bench_sh4_default;
extern const BenchKernelTable g_bench_sh4_aligned;
extern const BenchKernelTable g_bench_sh4_fast;
