#include "backend.h"
#include "wire.h"
#ifdef SD_PACK
#include "pipe_bake.h"
#include "pipes12.h"
#endif
#include <QDeadlineTimer>
#include <QFile>
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

namespace sd {
static_assert(sizeof(void *) == 8);
namespace {
struct Descriptor {
  int fd = -1;
  ~Descriptor() {
    if (fd >= 0)
      ::close(fd);
  }
};
bool failure(QString &error, const char *what, int code) {
  error =
      QString::fromLatin1(what) + ": " + QString::fromLocal8Bit(strerror(code));
  return false;
}
bool sendPacket(int socket, Op op, Input input) {
  Packet packet{Version, op, input};
  ssize_t n;
  do {
    n = send(socket, &packet, sizeof packet, MSG_NOSIGNAL | MSG_DONTWAIT);
  } while (n < 0 && errno == EINTR);
  return n == sizeof packet;
}
} // namespace

struct LinuxBackend::State {
  Descriptor channel;
  pid_t child = -1;
  const Exchange *view = nullptr;
  uint32_t tick = 0;

  ~State() {
    if (child > 0) {
      sendPacket(channel.fd, Op::Stop, {});
      shutdown(channel.fd, SHUT_WR);
      QDeadlineTimer grace(500);
      for (;;) {
        pid_t result = waitpid(child, nullptr, WNOHANG);
        if (result == child || (result < 0 && errno == ECHILD))
          break;
        if (grace.hasExpired()) {
          kill(child, SIGKILL);
          while (waitpid(child, nullptr, 0) < 0 && errno == EINTR) {
          }
          break;
        }
        usleep(1000);
      }
    }
    if (view)
      munmap(const_cast<Exchange *>(view), sizeof(Exchange));
  }

  bool receive(Op expected, QString &error) {
    QDeadlineTimer limit(5000);
    pollfd p{channel.fd, POLLIN, 0};
    int result;
    do {
      result = poll(&p, 1, int(limit.remainingTime()));
    } while (result < 0 && errno == EINTR && !limit.hasExpired());
    if (result < 0)
      return failure(error, "poll", errno);
    if (!result) {
      error = "Native worker timed out";
      return false;
    }
    Packet packet{};
    ssize_t n;
    do {
      n = recv(channel.fd, &packet, sizeof packet, MSG_TRUNC | MSG_DONTWAIT);
    } while (n < 0 && errno == EINTR);
    if (n != sizeof packet || packet.version != Version ||
        packet.op != expected || packet.input.tick != tick) {
      error = QStringLiteral("Missing or invalid native response at tick %1")
                  .arg(tick);
      return false;
    }
    return true;
  }
};

LinuxBackend::LinuxBackend() = default;
LinuxBackend::~LinuxBackend() = default;
void LinuxBackend::close() { state.reset(); }

bool LinuxBackend::open(const QString &path, QString &error,
                        const QStringList &args) {
  close();
  error.clear();
  auto s = std::make_unique<State>();
  Descriptor fd{
      memfd_create("singledeck-frame", MFD_CLOEXEC | MFD_ALLOW_SEALING)};
  if (fd.fd < 0 || ftruncate(fd.fd, sizeof(Exchange)) ||
      fcntl(fd.fd, F_ADD_SEALS, F_SEAL_GROW | F_SEAL_SHRINK | F_SEAL_SEAL) < 0)
    return failure(error, "Frame allocation", errno);
#ifdef SD_PACK
  if (!args.isEmpty()) {
    auto path = qEnvironmentVariable("SINGLEDECK_ART", SD_PACK);
    SurfaceInk material{};
    QImage image(path + "/wii-pipe.png");
    if (image.size() == QSize(96, 96)) {
      image = image.convertToFormat(QImage::Format_RGBA8888);
      PipeSurfaces::gradeWiiMaterial(image);

      bakePipe(material, image);
      QImage joint(path + "/wii-pipe-joint.png");
      if (joint.size() == QSize(24, 24))
        bakeJoint(material, joint);
    }
    if (material.ready) {
      if (pwrite(fd.fd, &material, sizeof material,
                 offsetof(Exchange, surfaces)) != sizeof material)
        return failure(error, "Surface material upload", errno);
    }
  }
#endif
  void *p = mmap(nullptr, sizeof(Exchange), PROT_READ, MAP_SHARED, fd.fd, 0);
  if (p == MAP_FAILED)
    return failure(error, "Frame mapping", errno);
  s->view = static_cast<const Exchange *>(p);
  int pair[2];
  if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, pair))
    return failure(error, "socketpair", errno);
  s->channel.fd = pair[0];
  Descriptor endpoint{pair[1]};
  // Sources must be above both child destinations, even when stdio is closed.
  Descriptor a{fcntl(endpoint.fd, F_DUPFD_CLOEXEC, Storage + 1)};
  Descriptor b{fcntl(fd.fd, F_DUPFD_CLOEXEC, Storage + 1)};
  if (a.fd < 0 || b.fd < 0)
    return failure(error, "duplicate handle", errno);
  posix_spawn_file_actions_t actions;
  int rc = posix_spawn_file_actions_init(&actions);
  if (rc)
    return failure(error, "spawn actions", rc);
  rc = posix_spawn_file_actions_adddup2(&actions, a.fd, Channel);
  if (!rc)
    rc = posix_spawn_file_actions_adddup2(&actions, b.fd, Storage);
  if (!rc)
    rc = posix_spawn_file_actions_addclosefrom_np(&actions, Storage + 1);
  auto exe = QFile::encodeName(path);
  QList<QByteArray> encoded{exe};
  for (const auto &arg : args)
    encoded.append(QFile::encodeName(arg));
  QList<char *> argv;
  for (auto &arg : encoded)
    argv.append(arg.data());
  argv.append(nullptr);
  pid_t child = -1;
  if (!rc)
    rc = posix_spawn(&child, exe.data(), &actions, nullptr, argv.data(),
                     environ);
  posix_spawn_file_actions_destroy(&actions);
  if (rc)
    return failure(error, "start native worker", rc);
  s->child = child;
  ::close(endpoint.fd);
  endpoint.fd = -1;
  ::close(a.fd);
  a.fd = -1;
  if (!s->receive(Op::Ready, error))
    return false;
  state = std::move(s);
  return true;
}

bool LinuxBackend::step(
    unsigned buttons, int x, int y, Snapshot &out, QString &error,
    bool captureArt,
    const std::function<void(const Artwork &)> &composePrevious) {
  error.clear();
  if (!state) {
    error = "Native worker is closed";
    return false;
  }
  if (x < 0 || y < 0)
    x = y = -1;
  Input input{++state->tick, buttons & 0xffffu, std::min(x, 255),
              std::min(y, 191), captureArt};
  if (!sendPacket(state->channel.fd, Op::Step, input)) {
    failure(error, "send step", errno);
    close();
    return false;
  }
  if (input.tick > 1 && composePrevious)
    composePrevious(state->view->slotsByTick[(input.tick - 1) & 1].art);
  if (!state->receive(Op::Done, error)) {
    close();
    return false;
  }
  // No other writer may touch this mapping until the next request.
  const Frame &f = state->view->slotsByTick[input.tick & 1];
  if (f.tick != input.tick || f.topIsMain > 1 || f.audioFrames > 1024 ||
      !memchr(f.state, 0, sizeof f.state) || f.used > sizeof f.blob) {
    error = "Invalid native frame";
    close();
    return false;
  }
  QImage pixels(reinterpret_cast<const uchar *>(f.pixels), 256, 384, 256 * 4,
                QImage::Format_RGBA8888);
  out = {input.tick,
         bool(f.topIsMain),
         pixels.copy(),
         QByteArray(reinterpret_cast<const char *>(f.blob), f.used),
         QByteArray(reinterpret_cast<const char *>(f.audio), f.audioFrames * 4),
         QByteArray(f.state)};
  return true;
}
const Artwork &LinuxBackend::artwork() const {
  return state->view->slotsByTick[state->tick & 1].art;
}
} // namespace sd
