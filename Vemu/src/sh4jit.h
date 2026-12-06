// SH-4 to x86-64 translator. Blocks of guest code are translated on first use and chained together; the guest state
// stays in the Sh4 object (no host register holds guest state between instructions), so the interpreter can take over
// at any instruction boundary. Anything the translator does not know runs through Sh4::execute().
#pragma once

#include "sh4.h"

namespace vemu {

class Jit {
public:
    static std::unique_ptr<Jit> create(Sh4 &cpu);       // null when the host lacks what the code needs
    virtual ~Jit() = default;
    virtual Sh4::Stop run(uint64_t end) = 0;            // as Sh4::run, up to the instruction count `end`
    virtual void flush() = 0;                           // forget all translated code
    virtual void written(uint32_t address) = 0;         // the guest or the machine wrote here
};

} // namespace vemu
