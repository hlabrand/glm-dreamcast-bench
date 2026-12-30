# Port Metadata
glm_PORTVERSION =       1.1.0

glm_MAINTAINER =        Hugo Labrande
glm_LICENSE =           MIT
glm_SHORT_DESC =        OpenGL Mathematics (GLM) C++ math library with SH4ZAM acceleration

glm_DEPENDENCIES =      sh4zam

# This port uses CMake.
glm_PORT_BUILD =        cmake

# Upstream fork branch until merged into https://github.com/g-truc/glm
glm_GIT_REPO =          https://github.com/hlabrand/glm
glm_GIT_BRANCH =        feat/sh4zam-backend
glm_GIT_HASH =          b5126cf1c694108abe58a4e4686e098ef632ff0d
glm_DOWNLOAD_URL =      ${glm_GIT_REPO}/archive/${glm_GIT_HASH}.tar.gz

# CMake configuration
glm_CMAKE_ARGS =        -DGLM_ENABLE_SIMD_SH4ZAM=ON -DGLM_BUILD_TESTS=OFF -DGLM_BUILD_LIBRARY=ON -Wno-dev
