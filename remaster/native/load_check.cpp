#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>
static_assert(sizeof(void *) == 4);
extern "C" uint32_t sd_load_stage(const uint8_t *, uint32_t);
extern "C" void hw_log(const char *, ...) { std::abort(); }

int main() {
  // The parent validates the exact input bytes before forwarding them.
  std::vector<uint8_t> rom(32u << 20);
  if (std::fread(rom.data(), 1, rom.size(), stdin) != rom.size() ||
      std::getc(stdin) != EOF)
    return 2;
  const uint32_t sum = sd_load_stage(rom.data(), rom.size());
  std::printf("Native program-data checksum %08x\n", sum);
  return sum == 0x8efd74ac ? 0 : 1;
}
