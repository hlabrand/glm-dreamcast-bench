#define GLM_FORCE_SH4ZAM
#define GLM_FORCE_DEFAULT_ALIGNED_GENTYPES
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_aligned.hpp>
#include <glm/detail/_sh4zam.hpp>

static_assert(sizeof(glm::vec3) == 12, "vec3 bloated past 12 bytes!");
static_assert(sizeof(glm::aligned_vec3) == 12, "aligned_vec3 bloated past 12 bytes!");
static_assert(alignof(glm::aligned_mat4) == alignof(shz_mat4x4_t), "aligned_mat4 alignment mismatch!");
#if defined(__sh__) || defined(__SH__)
static_assert(alignof(glm::aligned_mat4) == 8, "Dreamcast aligned_mat4 must be 8-byte aligned!");
#endif

constexpr glm::vec3 kUp(0.0f, 1.0f, 0.0f);
static_assert(kUp.y == 1.0f, "constexpr vec3 broken!");

int check_roundtrip() {
    glm::quat q = glm::sh4::from_shz_quat<glm::defaultp>(glm::sh4::to_shz_quat(glm::quat(1.0f, 0.0f, 0.0f, 0.0f)));
    return (q.w == 1.0f) ? 0 : 1;
}
