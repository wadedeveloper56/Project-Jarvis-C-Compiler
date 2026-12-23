/* Capstone Disassembly Engine */
/* By Nguyen Anh Quynh, 2018 */

#include <capstone/capstone.h>

#ifdef __cplusplus
extern "C" {
#endif

bool EVM_getInstruction(csh ud, const uint8_t *code, size_t code_len,
			MCInst *instr, uint16_t *size, uint64_t address,
			void *info);

#ifdef __cplusplus
}
#endif

#ifdef __cplusplus
extern "C" {
#endif

void EVM_get_insn_id(cs_struct *h, cs_insn *insn, unsigned int id);
const char *EVM_insn_name(csh handle, unsigned int id);
const char *EVM_group_name(csh handle, unsigned int id);

#ifdef __cplusplus
}
#endif
