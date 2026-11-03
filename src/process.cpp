#include "process.hpp"

#include <cerrno>
#include <cstring>

#ifndef _WIN32
#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;
#endif

namespace narrate {

#ifdef _WIN32

Result<ProcessResult> runProcess(const std::vector<std::string>&) {
  return Error{"running external programs is not supported in Windows builds of Narrate yet"};
}

#else

namespace {

constexpr std::size_t kMaxCaptured = 64 * 1024;

// Closes a descriptor when it goes out of scope.
class Fd {
 public:
  explicit Fd(int fd = -1) : fd_(fd) {}
  Fd(const Fd&) = delete;
  Fd& operator=(const Fd&) = delete;
  ~Fd() { reset(); }
  int get() const { return fd_; }
  void reset() {
    if (fd_ >= 0) ::close(fd_);
    fd_ = -1;
  }

 private:
  int fd_;
};

}  // namespace

Result<ProcessResult> runProcess(const std::vector<std::string>& argv) {
  if (argv.empty()) return Error{"no command to run"};

  int fds[2];
  if (::pipe(fds) != 0) return Error{std::string("pipe failed: ") + std::strerror(errno)};
  Fd readEnd(fds[0]);
  Fd writeEnd(fds[1]);

  posix_spawn_file_actions_t actions;
  posix_spawn_file_actions_init(&actions);
  posix_spawn_file_actions_addopen(&actions, 0, "/dev/null", O_RDONLY, 0);
  posix_spawn_file_actions_addopen(&actions, 1, "/dev/null", O_WRONLY, 0);
  posix_spawn_file_actions_adddup2(&actions, writeEnd.get(), 2);
  posix_spawn_file_actions_addclose(&actions, readEnd.get());
  posix_spawn_file_actions_addclose(&actions, writeEnd.get());

  std::vector<std::string> args = argv;
  std::vector<char*> pointers;
  for (std::string& a : args) pointers.push_back(a.data());
  pointers.push_back(nullptr);

  pid_t pid = 0;
  const int rc = ::posix_spawnp(&pid, pointers[0], &actions, nullptr, pointers.data(), environ);
  posix_spawn_file_actions_destroy(&actions);
  writeEnd.reset();
  if (rc != 0) {
    return Error{"cannot start '" + argv[0] + "': " + std::strerror(rc)};
  }

  ProcessResult result;
  char buffer[4096];
  for (;;) {
    const ssize_t got = ::read(readEnd.get(), buffer, sizeof buffer);
    if (got > 0) {
      if (result.stderrText.size() < kMaxCaptured) {
        result.stderrText.append(buffer, static_cast<std::size_t>(got));
      }
    } else if (got == 0 || errno != EINTR) {
      break;
    }
  }
  readEnd.reset();

  int status = 0;
  while (::waitpid(pid, &status, 0) < 0) {
    if (errno != EINTR) return Error{std::string("waitpid failed: ") + std::strerror(errno)};
  }
  if (WIFEXITED(status)) {
    result.exitCode = WEXITSTATUS(status);
  } else if (WIFSIGNALED(status)) {
    result.exitCode = 128 + WTERMSIG(status);
  }
  return result;
}

#endif

}  // namespace narrate
