#include "pulse/posix.hpp"
#include <csignal>

namespace pulse {
Ends::Ends(bool duplex) {
    int fds[2];
    if ((duplex ? socketpair(AF_UNIX, SOCK_STREAM, 0, fds) : pipe(fds)) < 0)
        fail(duplex ? "socketpair" : "pipe");
    rx = Fd(fds[0]);
    tx = Fd(fds[1]);
}

int reap(pid_t pid) {
    int status;
    while (waitpid(pid, &status, 0) < 0)
        if (errno != EINTR) fail("waitpid");
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
}

int launch(const char* path) {
    const auto child = fork();
    if (child < 0) fail("fork");
    if (!child) {
        execl(path, path, "--worker", static_cast<char*>(nullptr));
        _exit(127); // Do not flush inherited C++ buffers on exec failure.
    }
    return reap(child);
}
}  // namespace pulse
