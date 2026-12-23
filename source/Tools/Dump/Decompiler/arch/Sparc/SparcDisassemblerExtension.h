/* Capstone Disassembly Engine */
/* By Rot127 <unisono@quyllur.org>, 2025 */

#ifndef CS_SPARC_DISASSEMBLER_EXTENSION_H
#define CS_SPARC_DISASSEMBLER_EXTENSION_H

#include <capstone/capstone.h>

#ifdef __cplusplus
extern "C" {
#endif

bool Sparc_getFeatureBits(unsigned int mode, unsigned int feature);

#ifdef __cplusplus
}
#endif

#endif // CS_SPARC_DISASSEMBLER_EXTENSION_H
