#include "algorithm_limits.hpp"

#include <cstdio>
#include <sys/resource.h>
#include <unistd.h>

int main(int argc, char** argv) {
    if (argc < 3) {
        return 125;
    }

#if !defined(__MSYS__)
    const rlimit fileSize{gui::artifactLimit, gui::artifactLimit};
    if (setrlimit(RLIMIT_FSIZE, &fileSize) != 0) {
        std::perror("algorithm launch");
        return 125;
    }
#endif
    const rlimit coreSize{0, 0};
    if (setrlimit(RLIMIT_CORE, &coreSize) != 0 || chdir(argv[1]) != 0) {
        std::perror("algorithm launch");
        return 125;
    }

    execv(argv[2], argv + 2);
    std::perror("algorithm exec");
    return 127;
}
