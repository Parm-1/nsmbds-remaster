#include "wire.h"
#include <cerrno>
#include <poll.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#include <new>
#include <sys/prctl.h>
#include <signal.h>

using namespace sd;
static_assert(sizeof(void *) == 4);

static bool reply(Op op, uint32_t tick) {
  Packet response{Version, op, {tick, 0, -1, -1, 0}};
  ssize_t n;
  do {
    n = send(Channel, &response, sizeof response, MSG_NOSIGNAL);
  } while (n < 0 && errno == EINTR);
  return n == sizeof response;
}

int main(int argc, char **argv) {
  if (prctl(PR_SET_PDEATHSIG, SIGKILL))
    return 1;
  // Also cover the interval before prctl if the launching process has died.
  pollfd peer{Channel, POLLIN, 0};
  if (poll(&peer, 1, 0) < 0 || (peer.revents & (POLLHUP | POLLERR | POLLNVAL)))
    return 1;
  struct stat st{};
  if (fstat(Storage, &st) || st.st_size != sizeof(Exchange))
    return 2;
  auto p = mmap(nullptr, sizeof(Exchange), PROT_READ | PROT_WRITE, MAP_SHARED,
                Storage, 0);
  close(Storage);
  if (p == MAP_FAILED)
    return 3;
  Exchange &exchange = *new (p) Exchange;
#ifdef SD_CARTRIDGE
  sd::surfaceSheet = &exchange.surfaces;
  if (!sd::start(argc, argv))
    return 9;
#endif
  if (!reply(Op::Ready, 0))
    return 4;
  uint32_t tick = 0;
  for (;;) {
    Packet request{};
    ssize_t n;
    do {
      n = recv(Channel, &request, sizeof request, MSG_TRUNC);
    } while (n < 0 && errno == EINTR);
    if (n == 0)
      break;
    if (n != sizeof request || request.version != Version)
      return 5;
    if (request.op == Op::Stop)
      break;
    const auto &in = request.input;
    if (request.op != Op::Step || in.tick != ++tick)
      return 6;
    Frame &out = exchange.slotsByTick[tick & 1];
    out.used = out.audioFrames = 0;
    out.state[0] = 0;
    if (!render(in, out) || out.tick != tick || out.used > sizeof out.blob ||
        out.topIsMain > 1) {
      reply(Op::Failed, tick);
      return 7;
    }
    if (!reply(Op::Done, tick))
      return 8;
  }
#ifdef SD_CARTRIDGE
  sd::finish();
#endif
  munmap(p, sizeof(Exchange));
  return 0;
}
