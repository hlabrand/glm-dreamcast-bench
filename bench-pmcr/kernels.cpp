#include "bench_kernels.hpp"

// Pre-include standard and SH4ZAM headers before isolating the `glm` namespace
// so all four tiers link into one Dreamcast ELF with zero ODR/COMDAT collisions.
#include <cassert>
#include <cfloat>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <type_traits>
#include <utility>

#if !defined(GLM_FORCE_PURE)
#include <sh4zam/shz_sh4zam.h>
#endif

#define GLM_BENCH_STR2(x) #x
#define GLM_BENCH_STR(x)  GLM_BENCH_STR2(x)

#define glm GLM_BENCH_NS
#include <glm/glm.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/ext/quaternion_common.hpp>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/quaternion_geometric.hpp>
#include <glm/ext/quaternion_transform.hpp>
#include <glm/ext/quaternion_trigonometric.hpp>
#include <glm/gtc/quaternion.hpp>
#undef glm

namespace ns = GLM_BENCH_NS;

static_assert(sizeof(ns::vec3) == 12, "Expected 12-byte vec3 stride across all SH-4 tiers");
static_assert(sizeof(ns::vec4) == 16, "Expected 16-byte vec4 stride across all SH-4 tiers");
static_assert(sizeof(ns::quat) == 16, "Expected 16-byte quat stride across all SH-4 tiers");
static_assert(sizeof(ns::mat4) == 64, "Expected 64-byte mat4 stride across all SH-4 tiers");

#if defined(GLM_FORCE_PURE)
static_assert(GLM_ARCH == GLM_ARCH_UNKNOWN, "Pure tier must disable SIMD");
#else
static_assert((GLM_ARCH & GLM_ARCH_SH4ZAM_BIT) != 0, "SH4ZAM tier must set GLM_ARCH_SH4ZAM_BIT");
#endif

namespace
{
	__attribute__((noinline)) void k_vec3_dot(
		float* __restrict out_scalar,
		const float* __restrict a_xyz,
		const float* __restrict b_xyz,
		std::size_t n)
	{
		auto const* __restrict a = reinterpret_cast<ns::vec3 const*>(a_xyz);
		auto const* __restrict b = reinterpret_cast<ns::vec3 const*>(b_xyz);
		for (std::size_t i = 0; i < n; ++i)
			out_scalar[i] = ns::dot(a[i], b[i]);
	}

	__attribute__((noinline)) void k_vec3_normalize(
		float* __restrict out_xyz,
		const float* __restrict a_xyz,
		std::size_t n)
	{
		auto* __restrict out = reinterpret_cast<ns::vec3*>(out_xyz);
		auto const* __restrict a = reinterpret_cast<ns::vec3 const*>(a_xyz);
		for (std::size_t i = 0; i < n; ++i)
			out[i] = ns::normalize(a[i]);
	}

	__attribute__((noinline)) void k_vec3_reflect(
		float* __restrict out_xyz,
		const float* __restrict i_xyz,
		const float* __restrict n_xyz,
		std::size_t n)
	{
		auto* __restrict out = reinterpret_cast<ns::vec3*>(out_xyz);
		auto const* __restrict inc = reinterpret_cast<ns::vec3 const*>(i_xyz);
		auto const* __restrict nrm = reinterpret_cast<ns::vec3 const*>(n_xyz);
		for (std::size_t i = 0; i < n; ++i)
			out[i] = ns::reflect(inc[i], nrm[i]);
	}

	__attribute__((noinline)) void k_mat4_mul(
		float* __restrict out_m16,
		const float* __restrict a_m16,
		const float* __restrict b_m16,
		std::size_t n)
	{
		auto* __restrict out = reinterpret_cast<ns::mat4*>(out_m16);
		auto const* __restrict a = reinterpret_cast<ns::mat4 const*>(a_m16);
		auto const* __restrict b = reinterpret_cast<ns::mat4 const*>(b_m16);
		for (std::size_t i = 0; i < n; ++i)
			out[i] = a[i] * b[i];
	}

	__attribute__((noinline)) void k_mat4_transform_vec4(
		float* __restrict out_xyzw,
		const float* __restrict m16,
		const float* __restrict v_xyzw,
		std::size_t n)
	{
		auto* __restrict out = reinterpret_cast<ns::vec4*>(out_xyzw);
		auto const& m = *reinterpret_cast<ns::mat4 const*>(m16);
		auto const* __restrict v = reinterpret_cast<ns::vec4 const*>(v_xyzw);
		for (std::size_t i = 0; i < n; ++i)
			out[i] = m * v[i];
	}

	__attribute__((noinline)) void k_mat4_inverse(
		float* __restrict out_m16,
		const float* __restrict a_m16,
		std::size_t n)
	{
		auto* __restrict out = reinterpret_cast<ns::mat4*>(out_m16);
		auto const* __restrict a = reinterpret_cast<ns::mat4 const*>(a_m16);
		for (std::size_t i = 0; i < n; ++i)
			out[i] = ns::inverse(a[i]);
	}

	__attribute__((noinline)) void k_mat4_rotate_lookat(
		float* __restrict out_m16,
		const float* __restrict eye_xyz,
		const float* __restrict center_xyz,
		const float* __restrict angles,
		const float* __restrict axis_xyz,
		std::size_t n)
	{
		auto* __restrict out = reinterpret_cast<ns::mat4*>(out_m16);
		auto const* __restrict eye = reinterpret_cast<ns::vec3 const*>(eye_xyz);
		auto const* __restrict center = reinterpret_cast<ns::vec3 const*>(center_xyz);
		auto const* __restrict axis = reinterpret_cast<ns::vec3 const*>(axis_xyz);
		ns::vec3 const up(0.0f, 1.0f, 0.0f);
		for (std::size_t i = 0; i < n; ++i)
		{
			ns::mat4 const view = ns::lookAtRH(eye[i], center[i], up);
			out[i] = ns::rotate(view, angles[i], axis[i]);
		}
	}

	__attribute__((noinline)) void k_vec4_sincos(
		float* __restrict out_xyzw,
		const float* __restrict a_xyzw,
		std::size_t n)
	{
		auto* __restrict out = reinterpret_cast<ns::vec4*>(out_xyzw);
		auto const* __restrict a = reinterpret_cast<ns::vec4 const*>(a_xyzw);
		for (std::size_t i = 0; i < n; ++i)
			out[i] = ns::sin(a[i]) + ns::cos(a[i]);
	}

	__attribute__((noinline)) void k_quat_mul_vec3(
		float* __restrict out_xyz,
		const float* __restrict qa_xyzw,
		const float* __restrict qb_xyzw,
		const float* __restrict v_xyz,
		std::size_t n)
	{
		auto* __restrict out = reinterpret_cast<ns::vec3*>(out_xyz);
		auto const* __restrict qa = reinterpret_cast<ns::quat const*>(qa_xyzw);
		auto const* __restrict qb = reinterpret_cast<ns::quat const*>(qb_xyzw);
		auto const* __restrict v = reinterpret_cast<ns::vec3 const*>(v_xyz);
		for (std::size_t i = 0; i < n; ++i)
			out[i] = (qa[i] * qb[i]) * v[i];
	}

	__attribute__((noinline)) void k_quat_slerp(
		float* __restrict out_xyzw,
		const float* __restrict qa_xyzw,
		const float* __restrict qb_xyzw,
		const float* __restrict t_scalar,
		std::size_t n)
	{
		auto* __restrict out = reinterpret_cast<ns::quat*>(out_xyzw);
		auto const* __restrict qa = reinterpret_cast<ns::quat const*>(qa_xyzw);
		auto const* __restrict qb = reinterpret_cast<ns::quat const*>(qb_xyzw);
		for (std::size_t i = 0; i < n; ++i)
			out[i] = ns::slerp(qa[i], qb[i], t_scalar[i]);
	}
} // namespace

const BenchKernelTable GLM_BENCH_TABLE_SYM = {
	GLM_BENCH_STR(GLM_BENCH_TIER_NAME),
	(GLM_BENCH_ALLOW_MISALIGNED_MAT4 != 0),
	&k_vec3_dot,
	&k_vec3_normalize,
	&k_vec3_reflect,
	&k_mat4_mul,
	&k_mat4_transform_vec4,
	&k_mat4_inverse,
	&k_mat4_rotate_lookat,
	&k_vec4_sincos,
	&k_quat_mul_vec3,
	&k_quat_slerp
};
