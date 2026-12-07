// Runs functions of a flat SH-4 binary on the emulated CPU.
// usage: run BINARY LOAD_ADDRESS SEED FUNCTION_ADDRESS...   (hex)  -> one result per line
#include "sh4.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <vector>

using namespace vemu;

struct Plain : Bus {
    uint32_t ioRead(uint32_t a, unsigned) override { std::fprintf(stderr, "read of %08X\n", a); std::exit(1); }
    void ioWrite(uint32_t a, uint32_t, unsigned) override { std::fprintf(stderr, "write to %08X\n", a); std::exit(1); }
};

int main(int argc, char **argv)
{
    if (argc < 5) return 2;
    auto memory = std::make_unique<uint8_t[]>(Bus::RAM_SIZE);
    Plain bus;
    bus.ram = memory.get();
    std::ifstream in(argv[1], std::ios::binary);
    std::vector<char> image((std::istreambuf_iterator<char>(in)), {});
    const uint32_t at = (uint32_t)std::strtoul(argv[2], nullptr, 16), seed = (uint32_t)std::strtoul(argv[3], nullptr, 16);
    if (image.empty() || !Bus::isRam(at)) return 2;
    std::memcpy(bus.ramPtr(at), image.data(), image.size());
    const uint32_t back = 0x8C000100;
    std::memcpy(bus.ramPtr(back), &TRAP_OPCODE, 2);
    for (int i = 4; i < argc; i++) {
        Sh4 cpu(bus);
        cpu.pc = (uint32_t)std::strtoul(argv[i], nullptr, 16);
        cpu.pr = back;
        cpu.r[4] = seed;
        cpu.r[15] = 0x8D000000;
        cpu.fpscr = 0x000C0000;                 // as C code is entered (sdk/hook.S): PR = 1, nearest, flush denormals
        const Sh4::Stop stop = cpu.run(500000000);
        if (stop != Sh4::TRAP || cpu.pc != back) {
            std::fprintf(stderr, "function %s: %s at pc %08X\n", argv[i], cpu.fault ? cpu.fault : "did not return", cpu.pc);
            return 1;
        }
        std::printf("%08X\n", cpu.r[0]);
    }
    return 0;
}
