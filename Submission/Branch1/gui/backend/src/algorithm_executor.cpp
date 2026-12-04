#include "algorithm_executor.hpp"

#include <array>
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <mutex>
#include <poll.h>
#include <spawn.h>
#include <stdexcept>
#include <sys/wait.h>
#include <system_error>
#include <unistd.h>
#include <utility>

#if defined(__MSYS__)
#include "algorithm_limits.hpp"

#include <fstream>
#include <string_view>
#endif

namespace gui {
namespace {

using Clock = std::chrono::steady_clock;
constexpr std::size_t streamLimit = 256 * 1024;

const char* filename(Stage stage) {
    switch (stage) {
        case Stage::storage: return "gui_stage_01";
        case Stage::deletion: return "gui_stage_02";
        case Stage::modification: return "gui_stage_03";
        case Stage::sequentialSearch: return "gui_stage_04";
        case Stage::binarySearch: return "gui_stage_05";
        case Stage::bstSearch: return "gui_stage_06";
        case Stage::btreeSearch: return "gui_stage_07";
        case Stage::trieSearch: return "gui_stage_08";
        case Stage::openAddressing: return "gui_stage_09";
        case Stage::chaining: return "gui_stage_10";
        case Stage::insertionSort: return "gui_stage_11";
        case Stage::quickSort: return "gui_stage_12";
        case Stage::heapSort: return "gui_stage_13";
        case Stage::mergeSort: return "gui_stage_14";
        case Stage::sequentialReduction: return "gui_stage_15";
        case Stage::treePrefix: return "gui_stage_16";
        case Stage::entityRecognition: return "gui_stage_17";
        case Stage::relationExtraction: return "gui_stage_18";
        case Stage::graphConstruction: return "gui_stage_19";
        case Stage::stockRecommendation: return "gui_stage_20";
        case Stage::stockQa: return "gui_stage_21";
    }
    throw std::invalid_argument("Unknown algorithm stage");
}

void requireSuccess(int error) {
    if (error != 0) {
        throw std::system_error(error, std::generic_category());
    }
}

class FileDescriptor {
public:
    explicit FileDescriptor(int value = -1) : value_(value) {}
    FileDescriptor(const FileDescriptor&) = delete;
    FileDescriptor& operator=(const FileDescriptor&) = delete;
    FileDescriptor(FileDescriptor&& other) noexcept : value_(std::exchange(other.value_, -1)) {}
    ~FileDescriptor() { close(); }

    int get() const { return value_; }
    void close() noexcept {
        if (value_ >= 0) {
            ::close(std::exchange(value_, -1));
        }
    }

private:
    int value_;
};

struct Pipe {
    FileDescriptor read;
    FileDescriptor write;
};

Pipe makePipe() {
    int descriptors[2];
    if (pipe(descriptors) != 0) {
        requireSuccess(errno);
    }
    Pipe pipe{FileDescriptor(descriptors[0]), FileDescriptor(descriptors[1])};
    if (fcntl(pipe.read.get(), F_SETFD, FD_CLOEXEC) != 0 ||
        fcntl(pipe.write.get(), F_SETFD, FD_CLOEXEC) != 0 ||
        fcntl(pipe.read.get(), F_SETFL, O_NONBLOCK) != 0) {
        requireSuccess(errno);
    }
    return pipe;
}

class SpawnActions {
public:
    SpawnActions() { requireSuccess(posix_spawn_file_actions_init(&actions)); }
    ~SpawnActions() { posix_spawn_file_actions_destroy(&actions); }
    posix_spawn_file_actions_t actions{};
};

class SpawnAttributes {
public:
    SpawnAttributes() { requireSuccess(posix_spawnattr_init(&attributes)); }
    ~SpawnAttributes() { posix_spawnattr_destroy(&attributes); }
    posix_spawnattr_t attributes{};
};

class Child {
public:
    explicit Child(pid_t pid) : pid_(pid) {}
    ~Child() { stop(); }

    bool checkExit() {
#if defined(__MSYS__)
        // MSYS2 has no waitid(). Inspect the child without reaping its PID.
        std::ifstream status("/proc/" + std::to_string(pid_) + "/status");
        constexpr std::string_view state = "State:\t";
        for (std::string line; std::getline(status, line);) {
            if (line.compare(0, state.size(), state) == 0) {
                return line.size() > state.size() && line[state.size()] == 'Z';
            }
        }
        return false;
#else
        siginfo_t information{};
        if (waitid(P_PID, static_cast<id_t>(pid_), &information, WEXITED | WNOHANG | WNOWAIT) != 0) {
            if (errno != EINTR) requireSuccess(errno);
            return false;
        }
        return information.si_pid == pid_;
#endif
    }

    void stop() noexcept {
        if (!finished_) {
            // Keep the group leader waitable until cleanup so its PID cannot be reused.
            kill(-pid_, SIGKILL);
            pid_t waited;
            do {
                waited = waitpid(pid_, &status_, 0);
            } while (waited < 0 && errno == EINTR);
            reaped_ = waited == pid_;
            finished_ = true;
        }
    }

    int exitCode() const {
        if (!reaped_) return -1;
        if (WIFEXITED(status_)) {
            return WEXITSTATUS(status_);
        }
        return WIFSIGNALED(status_) ? 128 + WTERMSIG(status_) : -1;
    }

    bool exceedsArtifactLimit() const { return WIFSIGNALED(status_) && WTERMSIG(status_) == SIGXFSZ; }

private:
    pid_t pid_;
    int status_ = 0;
    bool reaped_ = false;
    bool finished_ = false;
};

bool drain(FileDescriptor& descriptor, std::string& target) {
    if (descriptor.get() < 0) {
        return true;
    }
    std::array<char, 4096> buffer{};
    while (true) {
        const auto count = read(descriptor.get(), buffer.data(), buffer.size());
        if (count > 0) {
            const auto bytes = static_cast<std::size_t>(count);
            if (bytes > streamLimit - target.size()) {
                return false;
            }
            target.append(buffer.data(), bytes);
        } else if (count == 0) {
            descriptor.close();
            return true;
        } else if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return true;
        } else if (errno != EINTR) {
            requireSuccess(errno);
        }
    }
}

#if defined(__MSYS__)
bool oversizedArtifact(const std::filesystem::path& directory) {
    // MSYS2 cannot enforce RLIMIT_FSIZE. Check the files emitted by the course programs.
    for (const auto* name : {"result.txt", "new_stocks.txt", "result.csv"}) {
        std::error_code error;
        const auto size = std::filesystem::file_size(directory / name, error);
        if (!error && size > artifactLimit) return true;
    }
    return false;
}
#endif

std::mutex spawnMutex;

}  // namespace

AlgorithmExecutor::AlgorithmExecutor(std::filesystem::path launcher, std::filesystem::path binaries,
                                     std::chrono::milliseconds timeout)
    : launcher_(std::move(launcher)), binaries_(std::move(binaries)), timeout_(timeout) {}

bool AlgorithmExecutor::available(Stage stage) const {
    return access(launcher_.c_str(), X_OK) == 0 && access((binaries_ / filename(stage)).c_str(), X_OK) == 0;
}

Execution AlgorithmExecutor::run(Stage stage, const std::filesystem::path& directory,
                                 const std::vector<std::string>& programArguments,
                                 const std::vector<std::string>& extraEnvironment,
                                 std::optional<std::chrono::milliseconds> timeout) const {
    const auto start = Clock::now();
    Execution result;
    try {
        // Keep descriptor setup serialized on POSIX platforms without atomic pipe2().
        std::unique_lock<std::mutex> spawnLock(spawnMutex);
        Pipe output = makePipe();
        Pipe error = makePipe();
        FileDescriptor input(open((directory / "input.txt").c_str(), O_RDONLY | O_CLOEXEC));
        if (input.get() < 0) {
            requireSuccess(errno);
        }

        SpawnActions actions;
        requireSuccess(posix_spawn_file_actions_adddup2(&actions.actions, input.get(), STDIN_FILENO));
        requireSuccess(posix_spawn_file_actions_adddup2(&actions.actions, output.write.get(), STDOUT_FILENO));
        requireSuccess(posix_spawn_file_actions_adddup2(&actions.actions, error.write.get(), STDERR_FILENO));
        SpawnAttributes attributes;
        requireSuccess(posix_spawnattr_setflags(&attributes.attributes, POSIX_SPAWN_SETPGROUP));
        requireSuccess(posix_spawnattr_setpgroup(&attributes.attributes, 0));

        std::vector<std::string> tokens{launcher_.string(), directory.string(), (binaries_ / filename(stage)).string()};
        tokens.insert(tokens.end(), programArguments.begin(), programArguments.end());
        std::vector<char*> arguments;
        arguments.reserve(tokens.size() + 1);
        for (auto& token : tokens) {
            arguments.push_back(token.data());
        }
        arguments.push_back(nullptr);
        char environmentPath[] = "PATH=/usr/bin:/bin";
        char environmentLocale[] = "LC_ALL=C";
        std::vector<char*> environment{environmentPath, environmentLocale};
        for (const auto& variable : extraEnvironment) {
            environment.push_back(const_cast<char*>(variable.c_str()));
        }
        environment.push_back(nullptr);
        pid_t pid;
        requireSuccess(posix_spawn(&pid, tokens.front().c_str(), &actions.actions, &attributes.attributes,
                                   arguments.data(), environment.data()));
        Child child(pid);
        input.close();
        output.write.close();
        error.write.close();
        spawnLock.unlock();

        const auto deadline = start + timeout.value_or(timeout_);
        while (true) {
            if (Clock::now() >= deadline) {
                result.status = ProcessStatus::timedOut;
                child.stop();
                break;
            }
            if (!drain(output.read, result.standardOutput) || !drain(error.read, result.standardError)) {
                result.status = ProcessStatus::outputLimit;
                child.stop();
                break;
            }
            const bool completed = output.read.get() < 0 && error.read.get() < 0 && child.checkExit();
#if defined(__MSYS__)
            if (oversizedArtifact(directory)) {
                result.status = ProcessStatus::outputLimit;
                child.stop();
                break;
            }
#endif
            if (completed) {
                child.stop();
                if (child.exceedsArtifactLimit()) {
                    result.status = ProcessStatus::outputLimit;
                } else if (child.exitCode() == 0) {
                    result.status = ProcessStatus::success;
                }
                break;
            }
            std::array<pollfd, 2> descriptors{{{output.read.get(), POLLIN, 0}, {error.read.get(), POLLIN, 0}}};
            const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now());
            const auto delay = remaining < std::chrono::milliseconds(10) ? remaining.count() : 10;
            if (poll(descriptors.data(), static_cast<nfds_t>(descriptors.size()),
                     delay > 0 ? static_cast<int>(delay) : 0) < 0 && errno != EINTR) {
                requireSuccess(errno);
            }
        }
        result.exitCode = child.exitCode();
    } catch (const std::system_error& error) {
        result.status = ProcessStatus::failed;
        result.standardError = error.what();
    }
    result.elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start);
    return result;
}

}  // namespace gui
