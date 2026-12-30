#include <kos.h>

#include <glm/glm.hpp>
#include <glm/ext.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_aligned.hpp>

#include <cmath>
#include <cstdio>

static_assert((GLM_ARCH & GLM_ARCH_SH4ZAM_BIT) != 0,
	"GLM_FORCE_SH4ZAM did not propagate from kos-ports/glm!");
static_assert(alignof(glm::aligned_mat4) == 8,
	"Dreamcast SH-4 aligned_mat4 should be 8-byte aligned for FMOV.D");
static_assert(sizeof(glm::aligned_vec3) == 12,
	"Dreamcast SH-4 aligned_vec3 should remain unpadded 12 bytes by default");

namespace
{
	bool approx(float a, float b, float eps)
	{
		return std::fabs(a - b) <= eps;
	}
}

int main()
{
	int err = 0;

	// 1. Quaternion slerp + angleAxis (FSCA on mediump) + XMTRX mat4_cast
	glm::quat const q0 = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
        glm::quat const q1 = glm::angleAxis(glm::pi<float>() * 0.75f, glm::vec3(0.0f, 0.0f, 1.0f));
	glm::quat const q_half = glm::slerp(q0, q1, 2.0f / 3.0f); // +90 deg around +Z: (1,0,0) -> (0,1,0)

	glm::mediump_vec2 const wave = glm::sin(glm::mediump_vec2(0.0f, glm::half_pi<float>()));
	if (!approx(wave.x, 0.0f, 1e-3f) || !approx(wave.y, 1.0f, 1e-3f))
		err += 1;

	// 2. 8-byte-aligned FMOV.D Model-View-Projection matrix pipeline
	glm::aligned_mat4 const model(glm::mat4_cast(q_half));
	glm::aligned_mat4 const view(glm::lookAtRH(
		glm::vec3(0.0f, 0.0f, 4.0f),
		glm::vec3(0.0f, 0.0f, 0.0f),
		glm::vec3(0.0f, 1.0f, 0.0f)));
	glm::aligned_mat4 const proj(glm::perspective(
		glm::radians(60.0f), 640.0f / 480.0f, 0.1f, 100.0f));

	glm::aligned_mat4 const mvp = proj * view * model;

	// 3. Lowp FSRRA lighting check (normalize + dot + reflect)
	glm::lowp_vec3 const normal = glm::normalize(glm::lowp_vec3(0.0f, 0.0f, 2.0f));
	glm::lowp_vec3 const light_dir = glm::normalize(glm::lowp_vec3(0.0f, 1.0f, 1.0f));
	float const ndotl = glm::clamp(glm::dot(normal, light_dir), 0.0f, 1.0f);
	if (!approx(ndotl, 0.70710678f, 2e-3f))
		err += 2;

	// 4. Transform 3D triangle to Dreamcast PVR screen space (x, y, z = 1/w)
	glm::vec3 const local_tri[3] = {
		glm::vec3( 1.0f,  0.0f, 0.0f), // rotated +90 deg Z -> (0, 1, 0) -> screen (320.0, ~136.08), 1/w = 0.25
		glm::vec3(-0.5f, -0.8f, 0.0f),
		glm::vec3(-0.5f,  0.8f, 0.0f)
	};

	pvr_vertex_t verts[3]{};
	for (int i = 0; i < 3; ++i)
	{
		glm::aligned_vec4 const clip = mvp * glm::aligned_vec4(local_tri[i], 1.0f);
		float const inv_w = 1.0f / clip.w;
		float const ndc_x = clip.x * inv_w;
		float const ndc_y = clip.y * inv_w;

		verts[i].flags = (i == 2) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
		verts[i].x = (ndc_x * 0.5f + 0.5f) * 640.0f;
		verts[i].y = (0.5f - ndc_y * 0.5f) * 480.0f;
		verts[i].z = inv_w;
		verts[i].u = 0.0f;
		verts[i].v = 0.0f;
		verts[i].argb = PVR_PACK_COLOR(1.0f, ndotl, 0.5f * ndotl, 1.0f);
		verts[i].oargb = 0;
	}

	if (!approx(verts[0].x, 320.0f, 0.05f))
		err += 4;
	if (!approx(verts[0].y, 136.077f, 0.05f))
		err += 8;
	if (!approx(verts[0].z, 0.25f, 1e-3f))
		err += 16;

	// 5. Submit 3 frames to the KOS PVR Tile Accelerator
	if (pvr_init_defaults() < 0)
	{
		err += 32;
	}
	else
	{
		pvr_poly_cxt_t cxt;
		pvr_poly_hdr_t hdr;
		pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);
		cxt.gen.culling = PVR_CULLING_NONE;
		pvr_poly_compile(&hdr, &cxt);

		for (int frame = 0; frame < 3; ++frame)
		{
			pvr_wait_ready();
			pvr_scene_begin();
			pvr_list_begin(PVR_LIST_OP_POLY);
			pvr_prim(&hdr, sizeof(hdr));
			for (int i = 0; i < 3; ++i)
				pvr_prim(&verts[i], sizeof(verts[i]));
			pvr_list_finish();
			pvr_scene_finish();
		}
	}

	std::printf("PVR v0=(%.2f, %.2f, 1/w=%.4f) ndotl=%.4f\n",
		static_cast<double>(verts[0].x),
		static_cast<double>(verts[0].y),
		static_cast<double>(verts[0].z),
		static_cast<double>(ndotl));

	if (err == 0)
		std::printf("\n[GLM_DC_PASS]\n");
	else
		std::printf("\n[GLM_DC_FAIL rc=%d]\n", err);
	std::fflush(stdout);
	return err;
}
