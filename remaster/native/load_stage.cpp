// Exercise the real internal cartridge loader without calling hw_boot or
// starting threads. Compile as a freestanding platform unit against the
// external checkout.
#include "sys_boot.cpp"

extern "C" u32 romdata_sum(void);
extern "C" u32 sd_load_stage(const u8 *data, u32 length) {
  hw_rom = data;
  hw_rom_size = length;
  return load_program_data() ? romdata_sum() : 0;
}
