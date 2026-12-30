# GLM_FORCE_SH4ZAM — Engineering Audit, Verification Matrix & Handoff Log

> **Transparency & AI-Assistance Note:** This SH-4 / Dreamcast backend for GLM (`GLM_FORCE_SH4ZAM`, targeting `sh4zam >= 0.11.0`) was developed with heavy AI assistance under human review. To make external code review and critique straightforward, this document separates **what has been empirically verified**, **the mechanism and blind spots of each test tier**, **every modification made outside `*_sh4.inl` files**, **bugs uncovered during SH-4 testing**, and **known mathematical or ABI edge cases**.

---

## 1. Verification Tiers: What Is Proven vs. What Remains Open

Because SH4ZAM provides both a portable C software backend (`SHZ_BACKEND=SW` on x86_64) and a Hitachi SH-4 inline-assembly backend (`SHZ_BACKEND=SH4` on Dreamcast), host testing alone does not verify SH-4 instruction lowering or inline-assembly constraints. Verification is split across five tiers (results and wall-clock timings below were recorded on an Ubuntu 24.04 x86_64 host using `sh-elf-gcc 15.2.0`, KallistiOS `v2.3.0`, `sh4zam v0.11.0`, and Flycast CLI; timings vary with host CPU speed):

| Verification Tier | Environment & Flags | Result | What This Tier Proves | Blind Spots (What It Does *Not* Prove) |
| :--- | :--- | :--- | :--- | :--- |
| **Tier 1: Host Sanitizer CTest** | x86_64 GCC, Ninja, `-fsanitize=address,undefined`, `SHZ_BACKEND=SW` (`v0.11.0`) | **189 / 189 passed** | C++17 template overload resolution, SFINAE qualifier gating (`highp` vs `mediump`/`lowp`), `constexpr` evaluation paths, `quat` `xyzw`/`wxyz` bridging, column-major `mat4` indexing, and host memory/UB safety. | Executes SH4ZAM's C software backend (`sqrtf`, `sinf`, scalar math, 16B `vector_size(16)` alignment); does not execute SH-4 inline assembly, `FIPR`/`FSCA`/`FSRRA` ULP behavior, or 8B `FMOV.D` alignment rules. |
| **Tier 2: SH-4 Cross-Compilation** | `kos-cmake`, `sh-elf-g++ 15.2.0`, KallistiOS `v2.3.0`, `-O3 -DNDEBUG -Werror -std=c++17` (default & `-DGLM_FORCE_SH4ZAM_FAST`) | **189 / 189 `.elf` targets built** | All 189 upstream GLM test translation units compile and link cleanly against `SHZ_BACKEND=SH4` inline assembly headers and 32-bit SuperH Newlib under `-Werror`, including `sizeof`/`alignof` static assertions. | Compile/link success does not execute instructions or validate runtime register constraints, GCC `-O3` inline-asm memory dependencies, or FPU tolerances. |
| **Tier 3: SH-4 Disassembly Audit** | `kos-c++ -O3 -DNDEBUG -S` and `kos-c++ -Og -DNDEBUG -S -Werror` | **Audited across M2–M4 kernels** | Confirms expected SH-4 hardware mnemonics (`fipr`, `fsrra`, `fsca`, `ftrv xmtrx`, `fschg`, `frchg`, `fmac`) emit inline without unintended Newlib `libm` `jsr` calls, while `highp` retains IEEE-754 paths and `-Og` debug builds inline cleanly. | Audits representative micro-functions rather than full register-pressure permutations across all 189 test binaries. |
| **Tier 4: Flycast Strict SH-4 Interpreter** | Flycast CLI (`config:Dynarec.Enabled=no`, serial console + `-Wl,--wrap=exit`) | **189 / 189 functional suites passed** (187 Release ELFs + 2 `-UNDEBUG` ELFs); **14 / 14** Aligned+WXYZ; **11 / 14** global Fast-Math | Bit-accurate software interpretation of SH-4 single-precision FPU, `XMTRX` register banks, `-O3` inline-asm stack scheduling, packed vs 8B-aligned `FMOV.D` `mat4` loads/stores, and `xyzw`/`wxyz` quaternion storage. Caught a real `-O3` dead-store bug in `test-gtx_euler_angle.elf` (fixed in `b5126cf1`). | Emulator HLE (`REIOS`) and virtual memory subsystem can be more permissive than physical SH7091 silicon on bus timing, cache behavior, and unaligned `FMOV.D` address-error traps (`EXPEVT 0x0E0`/`0x100`). |
| **Tier 5: Physical Dreamcast Silicon (SH7091)** | Real Sega Dreamcast via `dc-tool` + PMCR cycle counters | **Pending (M7)** | Ground-truth SH7091 FPU behavior, hardware `FMOV.D` alignment exception enforcement, `FSCA`/`FSRRA` silicon lookup table behavior, and real dual-issue / pipeline cycle speedups. | Not yet executed. |

---

## 2. Audit of Upstream / Non-`*_sh4.inl` Modifications ("Were Any Tests Weakened?")

* **Floating-point tolerances (`epsilon`) altered across all 189 tests:** **None (0).** Every numerical tolerance in `test/core`, `test/ext`, `test/gtc`, and `test/gtx` is unchanged from upstream `g-truc/glm` `master` (`6f14f479`).
* **Complete list of modifications outside new `*_sh4.inl` files and 3-line `*_simd.inl` include hooks:**
  1. `glm/detail/type_vec_simd.inl` (`ce8bedb7`, separate branch `fix/type-vec-simd-guard` with upstream PR opened): Wraps file in `#if GLM_ARCH & (GLM_ARCH_SSE2_BIT | GLM_ARCH_NEON_BIT)` to fix an upstream unclosed namespace bug when a non-SSE2/NEON `GLM_ARCH` bit is active.
  2. `CMakeLists.txt` & `glm/CMakeLists.txt` (`3679e697`): Adds `GLM_ENABLE_SIMD_SH4ZAM` option, defines `GLM_FORCE_SH4ZAM`, and links `sh4zam` (`kos-ports` target on `PLATFORM_DREAMCAST`, `find_path`/`find_library` + `Threads` on host `SHZ_SW`).
  3. `glm/simd/platform.h`, `glm/detail/setup.hpp`, `glm/detail/qualifier.hpp` (`3679e697`): Adds `GLM_ARCH_SH4ZAM_BIT`, startup `#pragma message` reporting, and `detail::storage` layout rules (`alignas(alignof(shz_mat4x4_t))` for `vec4`/`mat4`; unpadded 12-byte `vec3` unless `GLM_FORCE_SH4ZAM_PAD_VEC3` is defined).
  4. `glm/detail/type_quat.inl` (`d9eaeb78`): Adds `detail::compute_quat_mul<T, Q, Aligned>` struct (mirroring existing `compute_quat_add` / `compute_quat_sub`, matching the commented-out hook in upstream `type_quat_simd.inl`) and routes `qua::operator*=` through it.
  5. `glm/ext/matrix_transform.inl`, `glm/ext/quaternion_geometric.inl`, `glm/ext/quaternion_trigonometric.inl` (`9e3781ea`, `d9eaeb78`): Appends 3-line `#if GLM_ARCH & GLM_ARCH_SH4ZAM_BIT` include hooks at EOF where upstream did not yet have a companion `*_simd.inl` file.
  6. `test/core/core_type_aligned.cpp` (`3679e697`): Adjusts `test_vec3_aligned()` expected struct size from `48` to `32` strictly under `(GLM_ARCH & GLM_ARCH_SH4ZAM_BIT) && !defined(GLM_FORCE_SH4ZAM_PAD_VEC3)`, reflecting deliberate 12-byte unpadded `aligned_vec3` storage.
  7. `test/gtc/gtc_type_aligned.cpp` (`9124896d`): Adjusts `sizeof(my_vec4_aligned)` static assertion from `sizeof(aligned_vec4) * 2` (32B, assuming 16B alignment) to `sizeof(aligned_vec4) + alignof(aligned_vec4)` (24B on 8B-aligned SH-4; 32B on 16B-aligned host `SHZ_SW`) under `#if GLM_ARCH & GLM_ARCH_SH4ZAM_BIT`.
  8. `glm/gtc/random.inl` & `glm/gtx/string_cast.inl` (`9124896d`): Fixes an upstream 32-bit Newlib portability bug where `int32_t` is `long` rather than `int`, leaving `compute_linearRand` and `detail::prefix` undefined for plain `int` / `unsigned int` (`glm::ivec*`, `glm::uvec*`). Solved via size/signedness base templates (`compute_linearRand_int`, `prefix_int`) so both LP64 (`int32_t == int`) and 32-bit Newlib (`int32_t == long`) resolve cleanly.

---

## 3. Git Branch & Commit Inventory

* **Repository:** `origin` (`git@github.com:hlabrand/glm.git`), `upstream` (`https://github.com/g-truc/glm.git`)
* **Base upstream commit:** `6f14f479` (`upstream/master` — *Fix compilation with GLM_FORCE_SSE2*)
* **Prerequisite bugfix branch:** `fix/type-vec-simd-guard` (`ce8bedb7`)
* **Feature branch:** `feat/sh4zam-backend` (stacked on `ce8bedb7`):
  * **`3679e697`** — *Add GLM_FORCE_SH4ZAM platform detection, layout, and CMake plumbing*
    * New: `glm/simd/sh4zam.h`, `glm/detail/_sh4zam.hpp`
    * Modified: `CMakeLists.txt`, `glm/CMakeLists.txt`, `glm/simd/platform.h`, `glm/detail/setup.hpp`, `glm/detail/qualifier.hpp`, `test/core/core_type_aligned.cpp`
  * **`d3c0efeb`** — *Add SH4ZAM vector specializations for geometric, exponential, and common ops*
    * New: `glm/detail/func_geometric_sh4.inl`, `glm/detail/func_exponential_sh4.inl`, `glm/detail/func_common_sh4.inl`
    * Modified: `glm/detail/func_geometric_simd.inl`, `glm/detail/func_exponential_simd.inl`, `glm/detail/func_common_simd.inl`
  * **`9e3781ea`** — *Add SH4ZAM 4x4 matrix and transform specializations via XMTRX/FTRV*
    * New: `glm/detail/type_mat4x4_sh4.inl`, `glm/detail/func_matrix_sh4.inl`, `glm/ext/matrix_transform_sh4.inl`
    * Modified: `glm/detail/_sh4zam.hpp`, `glm/detail/type_mat4x4_simd.inl`, `glm/detail/func_matrix_simd.inl`, `glm/ext/matrix_transform.inl`
  * **`d9eaeb78`** — *Add SH4ZAM FSCA trigonometry and FIPR/XMTRX quaternion specializations*
    * New: `glm/detail/func_trigonometric_sh4.inl`, `glm/detail/type_quat_sh4.inl`, `glm/ext/quaternion_common_sh4.inl`, `glm/ext/quaternion_geometric_sh4.inl`, `glm/ext/quaternion_trigonometric_sh4.inl`, `glm/gtc/quaternion_sh4.inl`
    * Modified: `glm/detail/func_trigonometric_simd.inl`, `glm/detail/type_quat.inl`, `glm/detail/type_quat_simd.inl`, `glm/ext/quaternion_common_simd.inl`, `glm/ext/quaternion_geometric.inl`, `glm/ext/quaternion_trigonometric.inl`, `glm/gtc/quaternion_simd.inl`
  * **`9124896d`** — *Fix 32-bit Newlib integer traits and SH-4 aligned_vec4 test layout*
    * Modified: `glm/gtc/random.inl`, `glm/gtx/string_cast.inl`, `test/gtc/gtc_type_aligned.cpp`
  * **`b5126cf1`** — *Add 64-byte compiler memory fences in SH-4 mat4_bridge*
    * Modified: `glm/detail/_sh4zam.hpp`

---

## 4. Empirical Tier 4 Flycast Results & Bug Post-Mortem

### 4.1. Default-Precision Full 189-ELF Sweep (`build-dc`, `-O3 -DNDEBUG`)
Running all 189 cross-compiled `.elf` targets under Flycast's strict SH-4 interpreter (`config:Dynarec.Enabled=no`) initially passed **186 / 189** targets, exposing one genuine SH-4 `-O3` bug and two desktop `#ifdef NDEBUG` microbenchmark resource limits. After fixing `mat4_bridge` in `b5126cf1`, a full 189-ELF re-sweep confirmed **187 / 189 Release ELFs passing directly** in 465.6s (plus the 2 benchmark-heavy suites passing functionally under `-UNDEBUG`, totaling **189 / 189** functional test suites verified):

1. **Bug Caught & Fixed (`test-gtx_euler_angle.elf`, `rc=20` -> `PASS` in 1.24s after `b5126cf1`):**
   * **Symptom:** `test-gtx_euler_angle.elf` passed on x86_64 ASan/UBSan (`SHZ_SW`), passed on SH-4 with `-DGLM_FORCE_PURE` (1.33s), and passed on SH-4 with `-O0 -DGLM_FORCE_SH4ZAM` (1.37s), but failed with `rc=20` at `-O3 -DGLM_FORCE_SH4ZAM`.
   * **Root Cause in `sh4zam v0.11.0`:** In `sh4zam/inline/sh4/shz_xmtrx_sh4.inl.h`, `shz_xmtrx_apply_aligned4_4x4_sh4(const float matrix[16])` (line 664) and `shz_xmtrx_apply_reverse_aligned4_4x4_sh4(const float matrix[16])` (line 4848) declare their inline-assembly memory input constraint as `: "m" (*matrix)`. Because a C/C++ parameter `const float matrix[16]` decays to `const float*`, `sizeof(*matrix)` is **4 bytes (`matrix[0]`)** rather than 64 bytes (`*((const float (*)[16])matrix)`, which lines 396 and 1121 use). When a temporary 4-byte-aligned `glm::mat4` lands on a `4 (mod 8)` stack address at `-O3`, GCC Dead-Store Elimination deletes C++ stores to `matrix[1..15]` before `fmov.s @%[mtx]+` reads them.
   * **Fix in GLM (`b5126cf1`) & Upstream Report:** Added zero-instruction 64-byte `float[16]` compiler memory operand fences (`sh4::fence_mat4_read` / `sh4::fence_mat4_write` via `__asm__ __volatile__("" : ...)`) around `sh4::mat4_bridge` calls in `glm/detail/_sh4zam.hpp`, protecting GLM callers even against unpatched `sh4zam v0.11.0`, and prepared an upstream bug report for `gyrovorbis/sh4zam` covering lines 664 and 4848.
2. **Desktop `#ifdef NDEBUG` Heap Limit (`test-core_type_vec4.elf`):**
   * In `Release` builds (`-DNDEBUG`), `core_type_vec4.cpp` sets `Size = 1,000,000` and calls `test_perf_AoS(Size)` before the functional tests, requesting `48,001,024` bytes (~48 MB) via `sbrk` on a console with 16 MB total RAM (`std::bad_alloc`). Recompiled with `-UNDEBUG -O2 -DGLM_FORCE_SH4ZAM` (`Size = 1`), all functional, swizzle, and SIMD checks in `core_type_vec4.cpp` **passed in 1.21s**.
3. **Desktop `#ifdef NDEBUG` Scalar Integer Benchmark Duration (`test-core_func_integer_bit_count.elf`):**
   * In `Release` builds (`-DNDEBUG`), `core_func_integer_bit_count.cpp` runs eight multi-million-iteration scalar `pop0..pop7` `std::clock()` comparison loops (>350s under strict SH-4 software CPU interpretation). Recompiled with `-UNDEBUG -O2 -DGLM_FORCE_SH4ZAM`, all functional `bitCount` checks **passed in 1.18s**.
   * *(Note: `test-core_func_common.elf` also includes `#ifdef NDEBUG` `sign::perf` and `min_::perf` `clock()` loops and completed in **82.36s** with `PASS`; the remaining 186 Release ELFs completed in ~1.0s–9.1s each.)*

### 4.2. Sweep A (`-DGLM_FORCE_SH4ZAM_FAST`) & Sweep B (`-DGLM_FORCE_DEFAULT_ALIGNED_GENTYPES -DGLM_FORCE_QUAT_DATA_WXYZ`)
All 189 targets cross-compiled and linked cleanly (`[380/380]`) under `-O3 -DNDEBUG -DGLM_FORCE_SH4ZAM_FAST -Werror`. Below is the side-by-side Flycast Strict Interpreter comparison across the 14 M2–M4 math, matrix, projection, Euler, and quaternion test suites (timings reflect single runs on the test host):

| Test Suite (`.elf`) | Default Precision (`packed_highp`) | Sweep A: `GLM_FORCE_SH4ZAM_FAST` (`FSRRA` + `FSCA` forced on `highp`) | Sweep B: `ALIGNED_GENTYPES` (`FMOV.D`) + `QUAT_DATA_WXYZ` | Notes on Sweep A ULP Behavior |
| :--- | :--- | :--- | :--- | :--- |
| `test-core_func_geometric` | **PASS** (1.12s) | **PASS** (1.19s) | **PASS** (1.17s) | `FIPR` + `FSRRA` length/distance/normalize/refract within upstream epsilons |
| `test-core_func_exponential` | **PASS** (1.20s) | **PASS** (1.21s) | **PASS** (1.13s) | `shz_sqrtf_fsrra` / `shz_inv_sqrtf` within upstream epsilons |
| `test-core_func_matrix` | **PASS** (1.22s) | **PASS** (1.29s) | **PASS** (1.23s) | `shz_mat4x4_inverse` (`FSRRA` 1/det) + `determinant` + `transpose` pass |
| `test-core_func_trigonometric` | **PASS** (1.12s) | **PASS** (1.22s) | **PASS** (1.12s) | `FSCA` sin/cos/tan & polynomial inverse/hyperbolic trig pass |
| `test-core_type_mat4x4` | **PASS** (1.10s) | **PASS** (1.13s) | **PASS** (1.13s) | `4x FTRV XMTRX` `mat4 * mat4` & `mat4 * vec4` pass |
| `test-ext_matrix_transform` | **PASS** (1.18s) | **PASS** (1.12s) | **PASS** (1.13s) | `translate`, `scale`, `FSCA` `rotate`, and `FSRRA` `lookAtRH` pass |
| `test-gtc_matrix_transform` | **PASS** (1.17s) | **PASS** (1.14s) | **PASS** (1.16s) | Transform & clip-space checks pass |
| `test-gtx_projection` | **PASS** (1.33s) | **PASS** (1.18s) | **PASS** (1.15s) | `FIPR` dot projection checks pass |
| `test-gtx_euler_angle` | **PASS** (1.24s) | **FAIL (`rc=10`)** (1.21s) | **PASS** (1.20s) | Expected: compares `<cmath>` `eulerAngle*` vs `FSCA` `rotate` at `1e-5f`; 16-bit `FSCA` quantization on `(1.046, 0.52, -0.785)` is ~`1.5e-5`..`6.6e-5` (1 case x 10 axis orders = 10) |
| `test-ext_quaternion_common` | **PASS** (1.11s) | **FAIL (`rc=2`)** (1.15s) | **PASS** (1.12s) | Expected: tests `highp` `slerp` / `inverse` against `FLT_EPSILON` / `1e-6f`, tighter than 12-bit `FSRRA` (~`2.4e-4`) |
| `test-ext_quaternion_geometric` | **PASS** (1.11s) | **PASS** (1.15s) | **PASS** (1.09s) | `FIPR` `dot`, `cross`, and `FSRRA` `length`/`normalize` pass |
| `test-ext_quaternion_trigonometric` | **PASS** (1.12s) | **PASS** (1.19s) | **PASS** (1.15s) | `FSCA` `angle` / `angleAxis` and `FSRRA` `axis` pass |
| `test-ext_quaternion_transform` | **PASS** (1.09s) | **PASS** (1.23s) | **PASS** (1.12s) | Quaternion rotation transform checks pass |
| `test-gtc_quaternion` | **PASS** (1.11s) | **FAIL (`rc=4`)** (1.16s) | **PASS** (1.12s) | Expected: tests `highp` `quat_cast` / `slerp` / `normalize` at `1e-6f` vs 12-bit `FSRRA` (~`2.4e-4`) |

This calibration confirms why `highp` (GLM's default qualifier) defaults to `FSQRT`/`FDIV` and `<cmath>` trigonometry while `lowp`/`mediump` and opt-in `GLM_FORCE_SH4ZAM_FAST` unlock `FSRRA` and `FSCA`.

---

## 5. Function-by-Function Dispatch, Precision & SH-4 Instruction Matrix

### 5.1. Qualifier Precision Policy (`glm/detail/_sh4zam.hpp`)
* **Header Split:** `glm/simd/sh4zam.h` (included from `platform.h`) provides `#pragma GCC system_header`, `<sh4zam/shz_sh4zam.h>`, `SHZ_VERSION >= 0.11.0` verification, and `GLM_SH4_IS_CONST_EVAL()`. `glm/detail/_sh4zam.hpp` (included after `qualifier.hpp`) provides qualifier traits, type bridges, and `mat4_bridge`.
* **`sh4::use_fast_fsrra<Q>`:** Active for `packed_lowp`, `aligned_lowp`, or globally when `GLM_FORCE_SH4ZAM_FAST` is defined. Enables SH-4 `FSRRA` (~12-bit reciprocal square root, relative error $\pm 2^{-12} \approx 2.4 \times 10^{-4}$) for reciprocals, normalization, fast inverse, and `slerp`.
* **`sh4::use_fsca_trig<Q>`:** Active for `packed_lowp`, `aligned_lowp`, `packed_mediump`, `aligned_mediump`, or globally when `GLM_FORCE_SH4ZAM_FAST` or `GLM_FORCE_FAST_MATH` is defined. Enables SH-4 `FSCA` fixed-point lookup sin/cos (~16-bit angle quantization) and SH4ZAM inline polynomial inverse/hyperbolic trig.
* **`GLM_SH4_IS_CONST_EVAL()`:** Uses `__builtin_is_constant_evaluated()` on C++14+/GCC 9+ so compile-time `constexpr` calls evaluate scalar C++ rather than inline assembly.

### 5.2. Module M2 — Vector Operations (`vec2`, `vec3`, `vec4`, `float`)

| GLM Function | Header | Default (`highp`) Path | `mediump` Path | `lowp` / `GLM_FORCE_SH4ZAM_FAST` Path | `constexpr` Guard |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `dot(vec2/3/4)` | `func_geometric_sh4.inl` | `shz_vec2/3/4_dot` (`1x FIPR`) | Same (`1x FIPR`) | Same (`1x FIPR`) | Scalar fallback |
| `length(vec2/3/4)` | `func_geometric_sh4.inl` | `std::sqrt(shz_vec*_magnitude_sqr)` (`FIPR` + `FSQRT`) | Same (`FIPR` + `FSQRT`) | `shz_vec*_magnitude` (`FIPR` + `FSRRA`) | N/A (non-constexpr) |
| `distance(vec2/3/4)` | `func_geometric_sh4.inl` | `std::sqrt(mag_sqr(b - a))` (`FIPR` + `FSQRT`) | Same (`FIPR` + `FSQRT`) | `shz_vec*_distance` (`FIPR` + `FSRRA`) | N/A |
| `normalize(vec2/3/4)` | `func_geometric_sh4.inl` | `FIPR` mag_sqr + `1.0f / std::sqrt` (`FSQRT` + `FDIV`) | Same (`FSQRT` + `FDIV`) | `shz_vec*_normalize_safe` (`FIPR` + `FSRRA`) | N/A |
| `cross(vec3)` | `func_geometric_sh4.inl` | `shz_vec3_cross` (`FMAC` pairs) | Same | Same | Scalar fallback |
| `faceforward(vec2/3/4)` | `func_geometric_sh4.inl` | `shz_vec*_dot(Nref, I) < 0 ? N : -N` (`FIPR`) | Same | Same | N/A |
| `reflect(vec2/3/4)` | `func_geometric_sh4.inl` | `shz_vec*_reflect` (`FIPR` + `FMAC`) | Same | Same | N/A |
| `refract(vec2/3/4)` | `func_geometric_sh4.inl` | `FIPR` dot + `std::sqrt(k)` (`FSQRT`) | Same (`FSQRT`) | `shz_vec*_refract` (`FIPR` + `FSRRA`) | N/A |
| `sqrt(vec2/3/4)` | `func_exponential_sh4.inl` | Per-lane `std::sqrt` (`FSQRT`) | Same (`FSQRT`) | Per-lane `shz_sqrtf_fsrra` (`FSRRA`) | N/A |
| `inversesqrt(vec1/2/3/4)` | `func_exponential_sh4.inl` | `1.0f / std::sqrt` (`FSQRT` + `FDIV`) | Same (`FSQRT` + `FDIV`) | Per-lane `shz_inv_sqrtf` (`FSRRA`, disambiguates upstream `lowp`) | N/A |
| `abs`, `floor`, `trunc`, `round`, `ceil`, `fract`, `sign`, `mod`, `mix`, `step`, `smoothstep` | `func_common_sh4.inl` | SH4ZAM inline float / `FMAC` (`shz_fabsf`, `shz_floorf`, `shz_lerpf`, etc.; `mod` uses `std::floor` on `highp`/`mediump`) | Same | Same (`mod` uses `shz_fmodf` / `FSRRA` reciprocal) | `abs` & `mix` guarded |
| `min`, `max`, `clamp` | *(Upstream `func_common.inl`)* | Upstream `std::min` / `std::max` (preserves first-argument NaN semantics tested by `core_func_common`) | Upstream | Upstream | Upstream |

### 5.3. Module M3 — 4x4 Matrices & Transforms (`mat4`, `aligned_mat4`, `float`)

| GLM Function / Op | Header | Packed `mat4` (`4B` align) | `aligned_mat4` (`8B` SH-4 align) | Precision Gating & SH-4 Hardware Unit |
| :--- | :--- | :--- | :--- | :--- |
| `mat4 * vec4` | `type_mat4x4_sh4.inl` | `shz_xmtrx_load_unaligned_4x4` + `shz_xmtrx_transform_vec4` | `shz_xmtrx_load_4x4` (`FMOV.D`) + `shz_xmtrx_transform_vec4` | All qualifiers (`FTRV XMTRX, FV*`), `constexpr` guarded |
| `vec4 * mat4` | `type_mat4x4_sh4.inl` | `load_transpose_unaligned_4x4` + `shz_xmtrx_transform_vec4` | `load_transpose_4x4` + `shz_xmtrx_transform_vec4` | All qualifiers (`FTRV XMTRX, FV*`), `constexpr` guarded |
| `mat4 * mat4` | `type_mat4x4_sh4.inl` | `load_apply_store_unaligned_4x4` (+ 64B fences) | `load_apply_store_4x4` (`FMOV.D` + 64B fences) | All qualifiers (`4x FTRV XMTRX`), `constexpr` guarded |
| `mat4 + mat4`, `mat4 - mat4` | `type_mat4x4_sh4.inl` | `shz_vec4_add` / `sub` per column | Same | All qualifiers, `constexpr` guarded |
| `outerProduct(vec4, vec4)` | `func_matrix_sh4.inl` | `shz_vec4_scale` per column | Same | All qualifiers |
| `transpose(mat4)` | `func_matrix_sh4.inl` | `load_transpose_unaligned_4x4` + `store_unaligned_4x4` | `load_transpose_4x4` + `store_4x4` | All qualifiers (`XMTRX` back-bank load/store) |
| `determinant(mat4)` | `func_matrix_sh4.inl` | `load_unaligned_4x4` + `shz_xmtrx_determinant` | Direct `shz_mat4x4_determinant` | All qualifiers (`FMAC` cofactor expansion), `constexpr` guarded |
| `inverse(mat4)` | `func_matrix_sh4.inl` | `highp`/`mediump`: upstream Cramer (`1.0f / det`); `lowp`/fast: temp aligned `shz_mat4x4_inverse` | `highp`/`mediump`: upstream Cramer; `lowp`/fast: direct `shz_mat4x4_inverse` | `shz_mat4x4_inverse` uses `shz_invf_fsrra(det)` (`use_fast_fsrra<Q>`), `constexpr` guarded |
| `translate(mat4, vec3)` | `matrix_transform_sh4.inl` | `xmtrx_load` + `shz_xmtrx_translate` + `xmtrx_store` | `FMOV.D` load/store + `shz_xmtrx_translate` | All qualifiers, `constexpr` guarded |
| `scale(mat4, vec3)` | `matrix_transform_sh4.inl` | `xmtrx_load` + `shz_xmtrx_scale` + `xmtrx_store` | `FMOV.D` load/store + `shz_xmtrx_scale` | All qualifiers |
| `rotate(mat4, angle, axis)` | `matrix_transform_sh4.inl` | `highp`: `std::sin`/`cos` + `FSQRT` + `3x FTRV`; `mediump`/`lowp`/fast: `shz_xmtrx_rotate` (`FSCA` + `FTRV`) | Same precision tiers with `FMOV.D` load/store | Gated on `use_fsca_trig<Q>` |
| `lookAtRH(eye, center, up)` | `matrix_transform_sh4.inl` | `highp`/`mediump`: SFINAEs to upstream (`FSQRT`); `lowp`/fast: `shz_xmtrx_init_lookat` + `store_unaligned_4x4` | `lowp`/fast: `shz_xmtrx_init_lookat` + `store_4x4` | Gated on `use_fast_fsrra<Q>` |

### 5.4. Module M4 — Trigonometry & Quaternions (`vec1..4`, `qua<float, Q>`)

| GLM Function / Op | Header | Default (`highp`) Path | `mediump` Path | `lowp` / `GLM_FORCE_SH4ZAM_FAST` Path | Notes & `constexpr` |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `sin`, `cos`, `tan` (`vec1..4`) | `func_trigonometric_sh4.inl` | SFINAEs to upstream `<cmath>` | `shz_sinf` / `shz_cosf` / `shz_tanf` (`FSCA`) | Same (`FSCA`, `tan` uses `FSRRA`) | Stateless lambdas via `detail::functor1` (`-Og` safe) |
| `asin`, `acos`, `atan`, `sinh`, `cosh`, `tanh`, `asinh`, `acosh`, `atanh` (`vec1..4`) | `func_trigonometric_sh4.inl` | SFINAEs to upstream `<cmath>` | `shz_asinf`, `shz_atan2f`, etc. (`FSRRA` + `FMAC` polynomials) | Same | Scalar `atan(float, float)` specialized under `GLM_FORCE_SH4ZAM_FAST` / `GLM_FORCE_FAST_MATH` |
| `dot(qua, qua)` | `type_quat_sh4.inl` | `shz_quat_dot` (`1x FIPR`) | Same (`1x FIPR`) | Same (`1x FIPR`) | `constexpr` guarded |
| `qua * qua`, `qua *= qua`, `cross(qua, qua)` | `type_quat_sh4.inl`, `quaternion_geometric_sh4.inl` | `shz_quat_mult` (`4x FIPR` exact Hamilton product) | Same (`4x FIPR`) | Same (`4x FIPR`) | Layout-agnostic (`wxyz` & `xyzw`), `constexpr` guarded |
| `qua + qua`, `qua - qua`, `qua * s` | `type_quat_sh4.inl` | `shz_quat_add` / `sub` / `scale` | Same | Same | `constexpr` guarded |
| `qua / s` (`operator/=`) | `type_quat_sh4.inl` | IEEE `q / s` (`FDIV`) | IEEE `q / s` (`FDIV`) | `shz_quat_scale(q, shz_invf(s))` (`FSRRA`) | `constexpr` guarded |
| `qua * vec3`, `qua * vec4` | `type_quat_sh4.inl` | `shz_quat_transform_vec3` (`5x FIPR` + `3x FMAC`) | Same | Same | Assumes unit `qua` (see §7.3); `constexpr` guarded |
| `inverse(qua)` | `quaternion_common_sh4.inl` | `1.0f / dot(q, q)` (`1x FIPR` + `1x FDIV` + `4x FMUL`) | Same | `shz_quat_inv` (`FIPR` + `FSRRA`) | `constexpr` guarded |
| `normalize(qua)` | `quaternion_geometric_sh4.inl` | SFINAEs to upstream (`FIPR` `dot` + `FSQRT` + `FDIV`) | SFINAEs to upstream | `shz_quat_normalize_safe` (`FIPR` + `FSRRA`) | Preserves `1e-6f` `highp` tolerance in `gtc_quaternion` |
| `slerp(qua, qua, a)` | `quaternion_common_sh4.inl` | SFINAEs to upstream (`1x FIPR` `dot` + `<cmath>`) | SFINAEs to upstream | `shz_quat_slerp(y, x, 1.0f - a)` (`FIPR` + `FSCA` + `FSRRA`) | Argument swap matches GLM negative-dot sign (see §7.4) |
| `angle(qua)`, `angleAxis(a, v)` | `quaternion_trigonometric_sh4.inl` | SFINAEs to upstream `<cmath>` | `shz_quat_angle` / `shz_quat_from_axis_angle` (`1x FSCA`) | Same (`FSCA`) | Gated on `use_fsca_trig<Q>` |
| `axis(qua)` | `quaternion_trigonometric_sh4.inl` | SFINAEs to upstream (`FSQRT`) | SFINAEs to upstream | `shz_inv_sqrtf(1 - w*w)` (`FSRRA`) | Gated on `use_fast_fsrra<Q>` |
| `mat4_cast(qua)` | `gtc/quaternion_sh4.inl` | `shz_xmtrx_init_rotation_quat` + `mat4_bridge::xmtrx_store` | Same | Same | Direct `XMTRX` (`fschg`/`frchg` + `12x fmac`) |
| `quat_cast(mat4)` | `gtc/quaternion_sh4.inl` | SFINAEs to upstream (`FSQRT`) | SFINAEs to upstream | `shz_mat4x4_get_rotation_quat` (`FSRRA`) | Unaligned `memcpy` when `Q` is packed |

---

## 6. Audited SH-4 Assembly Spot-Checks (`kos-c++ -O3 -DNDEBUG -S`)

Representative functions compiled with `sh-elf-g++ 15.2.0` (`-std=c++17 -O3 -DNDEBUG -g0 -S -DGLM_FORCE_SH4ZAM`; note `-DNDEBUG` strips SH4ZAM's `SHZ_ASSERT_FPSCR_PR_(0)` debug branches, and `-S` / `-c` ensures `kos-c++` injects `${KOS_SYSROOT}/include`) were inspected to confirm hardware lowering:

* **`glm::sin(mediump_vec3)` (`_audit_sin3_med`):** Emits `3x fsca fpul, dr8` inline with zero `jsr` library calls (whereas `glm::sin(highp_vec3)` emits `3x jsr` to Newlib `_sinf`).
* **`glm::atan(mediump_vec2, mediump_vec2)` (`_audit_atan2_med`):** Emits `2x (fsrra + 5x fmac)` inline with zero `jsr` library calls.
* **`glm::quat * glm::quat` (`_audit_qmul`):** Emits `3x fipr fv4, fv0` + `1x fipr fv4, fv8` inline, zero `jsr`.
* **`glm::quat * glm::vec3` (`_audit_qrot_v3`):** Emits `fipr fv12, fv12`, `fipr fv12, fv8`, `3x fmac`, and `3x fipr fv4, fv*` inline, zero `jsr`.
* **`glm::angleAxis(float, mediump_vec3)` (`_audit_angle_axis_med`):** Emits `1x fsca fpul, dr8` inline, zero `jsr`.
* **`glm::mat4_cast(aligned_quat)` (`_audit_mat4_cast`):** Emits `fschg` / `frchg` bank switches + `12x fmac` directly into `XMTRX` + 64-bit pair stores, zero `jsr`.
* **`glm::slerp(lowp_quat, lowp_quat, float)` (`_audit_slerp_lo`):** Emits inline `fmac` + `2x fsrra` + `3x fsca` + `1x fsrra` + `4x fmac`, zero `jsr`.
* **Debug Inlining Check (`-Og -DNDEBUG -S -Werror`):** Verified across trig and quaternion fast paths so `SHZ_FORCE_INLINE` functions inline cleanly at debug optimization levels.

---

## 7. Known Behavioral Nuances, Edge Cases & Upstream Notes (Reviewer Checklist)

1. **8-Byte SH-4 Alignment vs. 16-Byte Host Alignment (`qualifier.hpp` & `mat4_bridge`):**
   * `detail::storage<4, float, true>` uses `alignas(alignof(shz_mat4x4_t))`, evaluating to **8 bytes** on 32-bit Dreamcast SH-4 (matching 32-bit Newlib `malloc` granularity and SH-4 `FMOV.D` 64-bit double-move alignment rules) and **16 bytes** on 64-bit hosts (`shz_vec4_t` uses `vector_size(16)` in `SHZ_SW`).
   * Default `glm::mat4` (`packed_highp`) is 4-byte aligned. Passing a 4-byte-aligned pointer to `shz_xmtrx_load_4x4` or `store_4x4` (`FMOV.D`) causes an unaligned address error on SH7091. `sh4::mat4_bridge<Q, detail::is_aligned<Q>::value>` routes packed `mat4` through `*_unaligned_4x4` and reserves unconditional `FMOV.D` for `aligned_*` qualifiers (or `GLM_FORCE_DEFAULT_ALIGNED_GENTYPES`).
2. **12-Byte Unpadded `aligned_vec3` Default:**
   * Unlike SSE/NEON where `aligned_vec3` pads to 16 bytes, SH-4 `FIPR` loads 3 floats + synthesized `0.0f` in registers, so `storage<3, float, true>` stays **12 bytes** (`alignas(4)`) by default to avoid inflating vertex buffers by 33%. Defining `GLM_FORCE_SH4ZAM_PAD_VEC3` restores 16-byte padded `aligned_vec3`.
3. **Non-Unit Quaternion Vector Rotation (`qua * vec3` and `qua * vec4`) — Reviewer Note:**
   * Upstream GLM implements `q * v` via $v + 2(w(\mathbf{u} \times \mathbf{v}) + \mathbf{u} \times (\mathbf{u} \times \mathbf{v}))$. SH4ZAM's `shz_quat_transform_vec3` evaluates $2(\mathbf{u}\cdot\mathbf{v})\mathbf{u} + (w^2 - \mathbf{u}\cdot\mathbf{u})\mathbf{v} + 2w(\mathbf{u}\times\mathbf{v})$ using 5 `FIPR` instructions.
   * For **unit rotation quaternions** ($w^2 + \mathbf{u}\cdot\mathbf{u} = 1$), both formulas produce the same result within ~1 ULP. For **non-unit quaternions** (e.g., $q = (2, 0, 0, 0)$), SH4ZAM computes $q v \bar{q} = |q|^2 v$ ($4v$), whereas GLM's cross-product shortcut yields $v$ when $\mathbf{u} = 0$. Upstream GLM rotation tests (`gtc_quaternion`) pass unit quaternions; reviewers should note this distinction if non-unit `q * v` behavior is desired.
4. **`glm::slerp` Negative-Dot Sign Convention:**
   * When `dot(x, y) < 0`, GLM negates the second operand (`z = -y`) while `shz_quat_slerp(q, p, t)` negates the first (`q1 = -q`). Calling `shz_quat_slerp(y, x, 1.0f - a)` aligns the negated operand and interpolation weights with GLM's component-wise sign checks in `gtc_quaternion.cpp`.
5. **Layout-Agnostic Quaternion Bridging (`GLM_FORCE_QUAT_DATA_WXYZ`):**
   * GLM defaults to `{x, y, z, w}` member order (`{w, x, y, z}` under `GLM_FORCE_QUAT_DATA_WXYZ`), whereas `shz_quat_t` is `{w, x, y, z}`. `sh4::to_shz_quat` / `from_shz_quat` translate via named members (`q.w, q.x, q.y, q.z` / `qua::wxyz(...)`) rather than `reinterpret_cast`, verified at runtime in Sweep B.
6. **Deliberately Unspecialized Matrix/Clip-Space & `min`/`max` Paths:**
   * `glm::min`, `glm::max`, `glm::clamp`: Kept on upstream `std::min`/`std::max` to preserve first-operand NaN return semantics asserted in `core_func_common`.
   * `ext/matrix_clip_space` (`perspective`, `ortho`, `frustum`): Left upstream because SH4ZAM's 3-parameter `shz_xmtrx_init_perspective` builds a Dreamcast PVR reversed-Z $1/w$ screen matrix rather than OpenGL's 4-parameter `[-1, 1]` / `[0, 1]` clip-space frustum, and SH4ZAM's `init_ortho` / `init_frustum` initialize identity + 4x `FTRV` rather than writing sparse non-zero entries directly.
   * `mat3` / `mat4x3`: Left upstream as cold or memory-bound paths compared to `mat4` `XMTRX`.
7. **Host ASan & Clang Notes:**
   * Host CTest runs with `ASAN_OPTIONS=new_delete_type_mismatch=0` due to an upstream bug in `test/core/core_type_vec4.cpp` (deletes a 24-byte derived heap object through a 4-byte base pointer lacking a virtual destructor; reproducible on unmodified upstream `master`).
   * Clang 16+ `-Weverything` requires `-Wno-unsafe-buffer-usage` on upstream GLM headers.
8. **Upstream `gyrovorbis/sh4zam` Bug Report & Feature Suggestions:**
   * **Bug (high priority):** `shz_xmtrx_apply_aligned4_4x4_sh4` (`shz_xmtrx_sh4.inl.h:664`) and `shz_xmtrx_apply_reverse_aligned4_4x4_sh4` (`shz_xmtrx_sh4.inl.h:4848`) use `: "m" (*matrix)` on a decayed `const float matrix[16]` parameter (4 bytes instead of 64 bytes), allowing GCC `-O3` DSE to drop stack stores to `matrix[1..15]`.
   * **Enhancements:** (a) Direct `XMTRX` column writes in `shz_xmtrx_init_lookat`, `init_ortho`, and `init_frustum` instead of `init_identity()` + 4x `FTRV`; (b) optional 4-parameter OpenGL `[-1, 1]` / `[0, 1]` `perspective` alongside PVR 3-parameter `perspective`; (c) unaligned `float[16]` overload for `shz_mat4x4_inverse`.

---

## 8. Reproducible Build & Verification Commands

### 8.1. Workspace Layout & Environment
* **Workspace (`$WORKDIR`):** `~/Hobbies/AI projects/Track B - Dreamcast/GLM`
* **Host `SHZ_SW` install:** `$WORKDIR/host-prefix` (`sh4zam v0.11.0` static library + headers)
* **Host CTest build dirs:** `$WORKDIR/build-host-pure` & `$WORKDIR/build-host-sh4zam`
* **Dreamcast SDK:** `/opt/toolchains/dc/kos` (`KallistiOS v2.3.0`, `sh-elf-gcc 15.2.0`, `kos-ports/sh4zam v0.11.0`)
* **Flycast CLI:** `~/.local/bin/flycast` -> `~/.local/opt/flycast/AppRun`

### 8.2. Tier 1 — Host ASan/UBSan CTest (189 Targets)
```bash
WORKDIR="$HOME/Hobbies/AI projects/Track B - Dreamcast/GLM"
cmake --build "$WORKDIR/build-host-sh4zam" -j"$(nproc)"
ASAN_OPTIONS=new_delete_type_mismatch=0 \
  ctest --test-dir "$WORKDIR/build-host-sh4zam" --output-on-failure --quiet -j"$(nproc)"
```

### 8.3. Tier 2 & Tier 4 — Dreamcast SH-4 Cross-Build & Flycast Strict Interpreter Runner
Because KOS's `_arch_main` passes `main()`'s return value to Newlib `exit(status)`—and Flycast's HLE `REIOS` BIOS reboots in a loop on `arch_exit()` without forwarding exit codes to Linux—`$WORKDIR/tools/dc_ctest_wrap.cpp` wraps `exit` (`-Wl,--wrap=exit`) to print `[GLM_DC_PASS]` or `[GLM_DC_FAIL rc=N]` over KOS serial before `arch_exit()`. Note the two-step `kos-cmake` configure so CMake's initial compiler ABI `try_compile` runs before `CMAKE_EXE_LINKER_FLAGS` adds `dc_ctest_wrap.o`:

```bash
source /opt/toolchains/dc/kos/environ.sh
WORKDIR="$HOME/Hobbies/AI projects/Track B - Dreamcast/GLM"

kos-cmake -S "$WORKDIR/glm" -B "$WORKDIR/build-dc" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DGLM_BUILD_TESTS=ON \
  -DGLM_ENABLE_SIMD_SH4ZAM=ON \
  -DGLM_ENABLE_CXX_17=ON

kos-c++ -std=c++17 -O2 -c "$WORKDIR/tools/dc_ctest_wrap.cpp" -o "$WORKDIR/build-dc/dc_ctest_wrap.o"

cmake -B "$WORKDIR/build-dc" \
  -DCMAKE_EXE_LINKER_FLAGS="-Wl,--wrap=exit dc_ctest_wrap.o"

cmake --build "$WORKDIR/build-dc" -j"$(nproc)"

mapfile -t ELFS < <(find "$WORKDIR/build-dc/test" -name "test-*.elf" | sort)
FLYCAST_TIMEOUT=150 python3 "$WORKDIR/tools/run_flycast_tests.py" "${ELFS[@]}"
```

---

## 9. Verification Roadmap Status (M1 -> M7)

- [x] **M1 — Platform Detection, Storage Layout & CMake Plumbing (`3679e697`)**
- [x] **M2 — Vector Geometric, Exponential & Common Kernels (`d3c0efeb`)**
- [x] **M3 — 4x4 Matrix Core & `XMTRX`/`FTRV` Transforms (`9e3781ea`, hardened in `b5126cf1`)**
- [x] **M4 — `FSCA` Trigonometry & `FIPR`/`XMTRX` Quaternions (`d9eaeb78`)**
- [x] **M5.1 — Full 189-Target Host ASan/UBSan + Flycast Strict SH-4 Interpreter Verification (`9124896d`, `b5126cf1`)**
- [x] **M5.2 — `GLM_FORCE_SH4ZAM_FAST` & `ALIGNED_GENTYPES` + `QUAT_DATA_WXYZ` Calibration Sweeps**
- [x] **M6 — `kos-ports/glm` Packaging & Downstream Dreamcast Smoke Test:** Packaged `kos-ports/glm` (`recipe.mk` + `pkg-descr`, `GLM_ENABLE_SIMD_SH4ZAM=ON`, `sh4zam` dependency) installing headers, `libglm.a`, and `glmConfig.cmake` into `${KOS_SYSROOT}`. Verified `<kos.h>` header hygiene, SH-4 `fschg`/`frchg`/`ftrv` emission, and 3-frame PowerVR Tile Accelerator submission across `glm::glm-header-only`, `glm::glm`, and plain KOS `Makefile` targets (`3/3` PASS on Flycast Strict Interpreter).
- [ ] **M7 — Physical Dreamcast Silicon & PMCR Cycle Benchmark ROM:** Run test + PMCR cycle benchmark ELF on physical SH7091 hardware via `dc-tool` to validate hardware `FMOV.D` alignment behavior and measure cycle speedups over scalar `-O3 -m4-single`.
