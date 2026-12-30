#include "bench_kernels.hpp"

#include <kos.h>
#include <dc/perfctr.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace
{
	constexpr std::size_t kVecCount  = 256;
	constexpr std::size_t kMatCount  = 64;
	constexpr std::size_t kVecPasses = 32;
	constexpr std::size_t kMatPasses = 32;
	constexpr std::size_t kTrials    = 5;

	alignas(32) float g_vec3_a[kVecCount * 3];
	alignas(32) float g_vec3_b[kVecCount * 3];
	alignas(32) float g_vec3_norm[kVecCount * 3];
	alignas(32) float g_vec3_eye[kMatCount * 3];
	alignas(32) float g_vec3_center[kMatCount * 3];
	alignas(32) float g_vec3_axis[kMatCount * 3];
	alignas(32) float g_angles[kMatCount];

	alignas(32) float g_vec4_a[kVecCount * 4];
	alignas(32) float g_quat_a[kVecCount * 4];
	alignas(32) float g_quat_b[kVecCount * 4];
	alignas(32) float g_slerp_t[kVecCount];

	alignas(32) float g_mat4_a[kMatCount * 16];
	alignas(32) float g_mat4_b[kMatCount * 16];
	// `&buf[1]` guarantees a 4 (mod 8) misaligned mat4 base address on SH-4
	alignas(32) float g_mat4_a_mis4[kMatCount * 16 + 4];
	alignas(32) float g_mat4_b_mis4[kMatCount * 16 + 4];

	alignas(32) float g_out_ref[kMatCount * 16 + 4];
	alignas(32) float g_out_cur[kMatCount * 16 + 4];

	bool g_use_prfc1 = true;

	void init_cycle_counter()
	{
		perf_cntr_clear(PRFC1);
		perf_cntr_start(PRFC1, PMCR_ELAPSED_TIME_MODE, PMCR_COUNT_CPU_CYCLES);
		uint64_t const c0 = perf_cntr_count(PRFC1);
		for (int i = 0; i < 256; ++i)
			__asm__ __volatile__("" : : "r"(i) : "memory");
		uint64_t const c1 = perf_cntr_count(PRFC1);
		g_use_prfc1 = (c1 > c0);
	}

	inline uint64_t read_cycles()
	{
		if (g_use_prfc1)
			return perf_cntr_count(PRFC1);
		return perf_cntr_timer_ns() / 5ULL;
	}

	void init_datasets()
	{
		for (std::size_t i = 0; i < kVecCount; ++i)
		{
			float const fi = static_cast<float>(i);
			float const x = 0.25f + 0.03125f * static_cast<float>(i % 37);
			float const y = -0.60f + 0.046875f * static_cast<float>(i % 29);
			float const z = 0.45f + 0.0234375f * static_cast<float>(i % 41);

			g_vec3_a[i * 3 + 0] = x;
			g_vec3_a[i * 3 + 1] = y;
			g_vec3_a[i * 3 + 2] = z;

			float const bx = -0.35f + 0.02f * static_cast<float>(i % 31);
			float const by =  0.50f - 0.03f * static_cast<float>(i % 23);
			float const bz =  0.20f + 0.025f * static_cast<float>(i % 19);
			g_vec3_b[i * 3 + 0] = bx;
			g_vec3_b[i * 3 + 1] = by;
			g_vec3_b[i * 3 + 2] = bz;

			float const inv_len = 1.0f / std::sqrt(x * x + y * y + z * z);
			g_vec3_norm[i * 3 + 0] = x * inv_len;
			g_vec3_norm[i * 3 + 1] = y * inv_len;
			g_vec3_norm[i * 3 + 2] = z * inv_len;

			g_vec4_a[i * 4 + 0] = -3.0f + 0.023f * fi;
			g_vec4_a[i * 4 + 1] = -1.5f + 0.011f * fi;
			g_vec4_a[i * 4 + 2] =  0.2f + 0.009f * fi;
			g_vec4_a[i * 4 + 3] =  2.8f - 0.019f * fi;

			// Unit quaternions in GLM {x, y, z, w} memory layout; negate odd `qb`
			// to exercise both positive-dot and negative-dot shortest-path slerp
			// while staying well clear (|dot| >= 0.72) of the dot == 0 equator:
			float const ha = 0.10f + 0.004f * static_cast<float>(i % 80);
			float const hb = 0.35f + 0.005f * static_cast<float>(i % 70);
			float const sa = std::sin(ha), ca = std::cos(ha);
			float const sb = std::sin(hb), cb = std::cos(hb);
			float const sign_b = (i & 1U) ? -1.0f : 1.0f;

			g_quat_a[i * 4 + 0] = g_vec3_norm[i * 3 + 0] * sa;
			g_quat_a[i * 4 + 1] = g_vec3_norm[i * 3 + 1] * sa;
			g_quat_a[i * 4 + 2] = g_vec3_norm[i * 3 + 2] * sa;
			g_quat_a[i * 4 + 3] = ca;

			float const binv = sign_b / std::sqrt(bx * bx + by * by + bz * bz);
			g_quat_b[i * 4 + 0] = (bx * binv) * sb;
			g_quat_b[i * 4 + 1] = (by * binv) * sb;
			g_quat_b[i * 4 + 2] = (bz * binv) * sb;
			g_quat_b[i * 4 + 3] = sign_b * cb;

			g_slerp_t[i] = 0.05f + 0.90f * (static_cast<float>(i % 64) / 63.0f);
		}

		for (std::size_t i = 0; i < kMatCount; ++i)
		{
			float const ang_a = 0.15f + 0.04f * static_cast<float>(i);
			float const ang_b = -0.25f + 0.03f * static_cast<float>(i);
			float const ca = std::cos(ang_a), sa = std::sin(ang_a);
			float const cb = std::cos(ang_b), sb = std::sin(ang_b);
			float const sx = 1.15f + 0.02f * static_cast<float>(i % 5);
			float const sy = 0.90f + 0.02f * static_cast<float>(i % 7);
			float const sz = 1.05f + 0.02f * static_cast<float>(i % 3);

			// Column-major well-conditioned TRS matrices (|det| > 0.9)
			float* ma = &g_mat4_a[i * 16];
			ma[0]  = sx * ca;  ma[1]  = sx * sa; ma[2]  = 0.0f; ma[3]  = 0.0f;
			ma[4]  = -sy * sa; ma[5]  = sy * ca; ma[6]  = 0.0f; ma[7]  = 0.0f;
			ma[8]  = 0.0f;     ma[9]  = 0.0f;    ma[10] = sz;   ma[11] = 0.0f;
			ma[12] = 0.2f * static_cast<float>(i % 5);
			ma[13] = -0.15f * static_cast<float>(i % 4);
			ma[14] = 0.3f * static_cast<float>(i % 6);
			ma[15] = 1.0f;

			float* mb = &g_mat4_b[i * 16];
			mb[0]  = cb;     mb[1]  = 0.0f; mb[2]  = -sb;   mb[3]  = 0.0f;
			mb[4]  = 0.0f;   mb[5]  = 1.1f; mb[6]  = 0.0f;  mb[7]  = 0.0f;
			mb[8]  = sb;     mb[9]  = 0.0f; mb[10] = cb;    mb[11] = 0.0f;
			mb[12] = -0.25f; mb[13] = 0.4f; mb[14] = -1.5f; mb[15] = 1.0f;

			g_vec3_eye[i * 3 + 0] = 1.5f + 0.1f * static_cast<float>(i % 7);
			g_vec3_eye[i * 3 + 1] = 0.8f + 0.05f * static_cast<float>(i % 5);
			g_vec3_eye[i * 3 + 2] = 4.0f + 0.1f * static_cast<float>(i % 9);

			g_vec3_center[i * 3 + 0] = 0.1f * static_cast<float>(i % 3);
			g_vec3_center[i * 3 + 1] = -0.1f * static_cast<float>(i % 4);
			g_vec3_center[i * 3 + 2] = 0.0f;

			g_angles[i] = 0.1f + 0.045f * static_cast<float>(i);
			g_vec3_axis[i * 3 + 0] = g_vec3_norm[i * 3 + 0];
			g_vec3_axis[i * 3 + 1] = g_vec3_norm[i * 3 + 1];
			g_vec3_axis[i * 3 + 2] = g_vec3_norm[i * 3 + 2];
		}

		std::memcpy(&g_mat4_a_mis4[1], g_mat4_a, sizeof(g_mat4_a));
		std::memcpy(&g_mat4_b_mis4[1], g_mat4_b, sizeof(g_mat4_b));
	}

	float compute_max_abs_err(const float* ref, const float* cur, std::size_t floats)
	{
		float max_e = 0.0f;
		for (std::size_t i = 0; i < floats; ++i)
		{
			float const e = std::fabs(ref[i] - cur[i]);
			if (std::isnan(e))
				return 999.0f;
			if (e > max_e)
				max_e = e;
		}
		return max_e;
	}

	struct KernelResult
	{
		const char* name;
		double cyc_per_op[4];
		float max_err[4];
		bool valid[4];
	};

	template<typename RunFn>
	double measure_best_cyc_per_op(RunFn&& fn, float* out_ptr, std::size_t item_count, std::size_t passes)
	{
		fn(out_ptr); // Warm up I-cache and O-cache

		uint64_t best_cycles = ~uint64_t(0);
		for (std::size_t t = 0; t < kTrials; ++t)
		{
			uint64_t const start = read_cycles();
			for (std::size_t p = 0; p < passes; ++p)
			{
				__asm__ __volatile__("" : "+m"(*out_ptr));
				fn(out_ptr);
				__asm__ __volatile__("" : : "m"(*out_ptr));
			}
			uint64_t const elapsed = read_cycles() - start;
			if (elapsed < best_cycles)
				best_cycles = elapsed;
		}
		return static_cast<double>(best_cycles) / static_cast<double>(passes * item_count);
	}
} // namespace

int main()
{
	init_cycle_counter();
	init_datasets();

	const BenchKernelTable* const tiers[4] = {
		&g_bench_pure,
		&g_bench_sh4_default,
		&g_bench_sh4_aligned,
		&g_bench_sh4_fast
	};

	constexpr std::size_t kNumKernels = 11;
	KernelResult results[kNumKernels]{};
	int err_flags = 0;

	auto run_row = [&](
		std::size_t row_idx,
		const char* label,
		std::size_t item_count,
		std::size_t out_floats,
		std::size_t passes,
		bool misaligned4_mode,
		float tol_highp,
		float tol_fast,
		auto&& invoke_tier)
	{
		results[row_idx].name = label;
		float* const ref_buf = misaligned4_mode ? &g_out_ref[1] : g_out_ref;
		float* const cur_buf = misaligned4_mode ? &g_out_cur[1] : g_out_cur;

		for (std::size_t ti = 0; ti < 4; ++ti)
		{
			if (misaligned4_mode && !tiers[ti]->supports_misaligned_mat4)
			{
				results[row_idx].valid[ti] = false;
				results[row_idx].cyc_per_op[ti] = 0.0;
				results[row_idx].max_err[ti] = 0.0f;
				continue;
			}

			results[row_idx].valid[ti] = true;
			float* const target_buf = (ti == 0) ? ref_buf : cur_buf;
			std::memset(target_buf, 0, out_floats * sizeof(float));

			results[row_idx].cyc_per_op[ti] = measure_best_cyc_per_op(
				[&](float* out) { invoke_tier(*tiers[ti], out); },
				target_buf,
				item_count,
				passes);

			if (ti == 0)
			{
				results[row_idx].max_err[ti] = 0.0f;
			}
			else
			{
				float const max_e = compute_max_abs_err(ref_buf, cur_buf, out_floats);
				results[row_idx].max_err[ti] = max_e;
				float const limit = (ti == 3) ? tol_fast : tol_highp;
				if (!(max_e <= limit))
				{
					std::printf("[ERR] %-20s tier %-10s max_err=%.6g > limit=%.6g\n",
						label, tiers[ti]->tier_name, static_cast<double>(max_e), static_cast<double>(limit));
					err_flags |= (1 << static_cast<int>(row_idx));
				}
			}
		}
	};

	run_row(0, "vec3::dot", kVecCount, kVecCount, kVecPasses, false, 1e-5f, 1e-5f,
		[](const BenchKernelTable& t, float* out) {
			t.vec3_dot(out, g_vec3_a, g_vec3_b, kVecCount);
		});

	run_row(1, "vec3::normalize", kVecCount, kVecCount * 3, kVecPasses, false, 1e-5f, 2e-3f,
		[](const BenchKernelTable& t, float* out) {
			t.vec3_normalize(out, g_vec3_a, kVecCount);
		});

	run_row(2, "vec3::reflect", kVecCount, kVecCount * 3, kVecPasses, false, 1e-5f, 1e-5f,
		[](const BenchKernelTable& t, float* out) {
			t.vec3_reflect(out, g_vec3_a, g_vec3_norm, kVecCount);
		});

	run_row(3, "mat4 * mat4 (8B)", kMatCount, kMatCount * 16, kMatPasses, false, 1e-4f, 1e-4f,
		[](const BenchKernelTable& t, float* out) {
			t.mat4_mul(out, g_mat4_a, g_mat4_b, kMatCount);
		});

	run_row(4, "mat4 * mat4 (4B mis)", kMatCount, kMatCount * 16, kMatPasses, true, 1e-4f, 1e-4f,
		[](const BenchKernelTable& t, float* out) {
			t.mat4_mul(out, &g_mat4_a_mis4[1], &g_mat4_b_mis4[1], kMatCount);
		});

	run_row(5, "mat4 * vec4", kVecCount, kVecCount * 4, kVecPasses, false, 1e-4f, 1e-4f,
		[](const BenchKernelTable& t, float* out) {
			t.mat4_transform_vec4(out, g_mat4_a, g_vec4_a, kVecCount);
		});

	run_row(6, "mat4::inverse", kMatCount, kMatCount * 16, kMatPasses, false, 1e-4f, 1.5e-2f,
		[](const BenchKernelTable& t, float* out) {
			t.mat4_inverse(out, g_mat4_a, kMatCount);
		});

	run_row(7, "lookAtRH + rotate", kMatCount, kMatCount * 16, kMatPasses, false, 1e-4f, 1.5e-2f,
		[](const BenchKernelTable& t, float* out) {
			t.mat4_rotate_lookat(out, g_vec3_eye, g_vec3_center, g_angles, g_vec3_axis, kMatCount);
		});

	run_row(8, "vec4 sin + cos", kVecCount, kVecCount * 4, kVecPasses, false, 1e-5f, 2e-3f,
		[](const BenchKernelTable& t, float* out) {
			t.vec4_sincos(out, g_vec4_a, kVecCount);
		});

	run_row(9, "(q1 * q2) * vec3", kVecCount, kVecCount * 3, kVecPasses, false, 1e-4f, 1e-4f,
		[](const BenchKernelTable& t, float* out) {
			t.quat_mul_vec3(out, g_quat_a, g_quat_b, g_vec3_a, kVecCount);
		});

	run_row(10, "quat::slerp", kVecCount, kVecCount * 4, kVecPasses, false, 1e-4f, 5e-3f,
		[](const BenchKernelTable& t, float* out) {
			t.quat_slerp(out, g_quat_a, g_quat_b, g_slerp_t, kVecCount);
		});

	std::printf("\n========================================================================================\n");
	std::printf("GLM SH-4 / Dreamcast PMCR Cycle Benchmark (best of %zu trials, hot I/O-cache)\n", kTrials);
	std::printf("Clock source: %s\n",
		g_use_prfc1 ? "SH-4 PMCR PRFC1 (PMCR_ELAPSED_TIME_MODE, CPU cycles)"
		            : "perf_cntr_timer_ns() / 5 (fallback)");
	std::printf("Note: Run on physical SH7091 via dc-tool for hardware pipeline/cache/FMOV.D ground truth.\n");
	std::printf("========================================================================================\n\n");

	std::printf("| %-20s | %10s | %17s | %17s | %17s |\n",
		"Kernel", "Pure (cyc)", "SH4ZAM (cyc / x)", "Aligned (cyc / x)", "Fast (cyc / x)");
	std::printf("| %-20s | %10s | %17s | %17s | %17s |\n",
		"--------------------", "----------", "-----------------", "-----------------", "-----------------");

	for (std::size_t r = 0; r < kNumKernels; ++r)
	{
		double const base = results[r].cyc_per_op[0];
		char col_str[3][32];
		for (std::size_t ti = 1; ti < 4; ++ti)
		{
			if (!results[r].valid[ti])
			{
				snprintf(col_str[ti - 1], sizeof(col_str[ti - 1]), "%17s", "N/A (req 8B)");
			}
			else
			{
				double const c = results[r].cyc_per_op[ti];
				double const spd = (c > 0.0) ? (base / c) : 0.0;
				snprintf(col_str[ti - 1], sizeof(col_str[ti - 1]), "%8.1f (%5.2fx)", c, spd);
			}
		}
		std::printf("| %-20s | %10.1f | %17s | %17s | %17s |\n",
			results[r].name, base, col_str[0], col_str[1], col_str[2]);
	}

	std::printf("\nMax |err| vs GLM_FORCE_PURE:\n");
	std::printf("| %-20s | %14s | %14s | %14s |\n",
		"Kernel", "SH4ZAM", "Aligned", "Aligned+Fast");
	std::printf("| %-20s | %14s | %14s | %14s |\n",
		"--------------------", "--------------", "--------------", "--------------");
	for (std::size_t r = 0; r < kNumKernels; ++r)
	{
		char e1[24], e2[24], e3[24];
		snprintf(e1, sizeof(e1), "%.3e", static_cast<double>(results[r].max_err[1]));
		if (results[r].valid[2])
			snprintf(e2, sizeof(e2), "%.3e", static_cast<double>(results[r].max_err[2]));
		else
			snprintf(e2, sizeof(e2), "N/A");
		if (results[r].valid[3])
			snprintf(e3, sizeof(e3), "%.3e", static_cast<double>(results[r].max_err[3]));
		else
			snprintf(e3, sizeof(e3), "N/A");

		std::printf("| %-20s | %14s | %14s | %14s |\n",
			results[r].name, e1, e2, e3);
	}

	if (err_flags == 0)
		std::printf("\n[GLM_DC_PASS]\n");
	else
		std::printf("\n[GLM_DC_FAIL rc=%d]\n", err_flags);
	std::fflush(stdout);
	return err_flags;
}
