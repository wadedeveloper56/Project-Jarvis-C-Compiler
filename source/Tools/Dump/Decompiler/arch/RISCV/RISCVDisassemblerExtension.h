#ifndef CS_RISCV_DISASSEMBLER_EXTENSION_H
#define CS_RISCV_DISASSEMBLER_EXTENSION_H

#include "../../cs_priv.h"

#ifdef __cplusplus
extern "C" {
#endif

bool RISCV_getFeatureBits(unsigned int mode, unsigned int feature);

#ifdef __cplusplus
}
#endif

#endif // CS_RISCV_DISASSEMBLER_EXTENSION_H
