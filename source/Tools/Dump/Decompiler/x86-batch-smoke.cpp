#include <capstone/capstone.h>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cstdio>

int main()
{
	const std::uint8_t code[] = {0x48, 0x89, 0xD8, 0x90, 0xC3};
	csh handle{};
	if (cs_open(CS_ARCH_X86, CS_MODE_64, &handle) != CS_ERR_OK)
	{
		return 1;
	}

	cs_insn* instructions = nullptr;
	const auto count = cs_disasm(handle, code, sizeof(code), 0x1000, 0, &instructions);
	if (count != 3 || std::strcmp(instructions[0].mnemonic, "mov") != 0 ||
		std::strcmp(instructions[0].op_str, "rax, rbx") != 0 ||
		instructions[0].address != 0x1000 || std::strcmp(instructions[1].mnemonic, "nop") != 0 ||
		instructions[1].address != 0x1003 || std::strcmp(instructions[2].mnemonic, "ret") != 0 ||
		instructions[2].address != 0x1004)
	{
		cs_free(instructions, count);
		cs_close(&handle);
		return 2;
	}

	for (std::size_t i = 0; i < count; ++i)
	{
		std::printf("0x%llx: %s %s\n", static_cast<unsigned long long>(instructions[i].address),
			instructions[i].mnemonic, instructions[i].op_str);
	}

	cs_free(instructions, count);
	cs_close(&handle);
	return 0;
}
