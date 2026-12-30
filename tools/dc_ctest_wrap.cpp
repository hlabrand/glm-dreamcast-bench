#include <cstdio>

extern "C" [[noreturn]] void __real_exit(int status);
extern "C" [[noreturn]] void __wrap_exit(int status);

extern "C" [[noreturn]] void __wrap_exit(int status)
{
	if (status == 0)
		std::printf("\n[GLM_DC_PASS]\n");
	else
		std::printf("\n[GLM_DC_FAIL rc=%d]\n", status);
	std::fflush(stdout);
	__real_exit(status);
}
