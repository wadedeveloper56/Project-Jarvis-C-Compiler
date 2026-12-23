/* Capstone Disassembly Engine */
/* By Nguyen Anh Quynh <aquynh@gmail.com>, 2013-2015 */

#ifndef CS_XCOREDISASSEMBLER_H
#define CS_XCOREDISASSEMBLER_H

#include "capstone/capstone.h"
#include "../../MCRegisterInfo.h"
#include "../../MCInst.h"

#ifdef __cplusplus
extern "C" {
#endif

void XCore_init(MCRegisterInfo *MRI);

bool XCore_getInstruction(csh ud, const uint8_t *code, size_t code_len,
			  MCInst *instr, uint16_t *size, uint64_t address,
			  void *info);

#ifdef __cplusplus
}
#endif

#endif
