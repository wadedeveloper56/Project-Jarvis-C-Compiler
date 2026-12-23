/* Capstone Disassembly Engine */
/* By Dmitry Sibirtsev <sibirtsevdl@gmail.com>, 2023 */

#ifndef CS_ALPHADISASSEMBLER_H
#define CS_ALPHADISASSEMBLER_H

#if !defined(_MSC_VER) || !defined(_KERNEL_MODE)
#include <stdint.h>
#endif

#include "../../MCDisassembler.h"
#include "../../MCInst.h"
#include "../../MCRegisterInfo.h"
#include <capstone/capstone.h>

#ifdef __cplusplus
extern "C" {
#endif

void Alpha_init(MCRegisterInfo *MRI);
DecodeStatus ALPHA_LLVM_getInstruction(csh handle, const uint8_t *Bytes,
					   size_t ByteLen, MCInst *MI,
					   uint16_t *Size, uint64_t Address,
					   void *Info);

#ifdef __cplusplus
}
#endif

#endif // CS_ALPHADISASSEMBLER_H