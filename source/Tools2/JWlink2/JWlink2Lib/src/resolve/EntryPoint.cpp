#include <jwlink2/resolve/EntryPoint.h>

namespace jwlink2
{
	std::optional<std::string> infer_entry_point(const LinkOptions& options, TargetMachine machine)
	{
		if (options.entry_symbol) return options.entry_symbol;
		if (options.output_kind == OutputKind::Dll)
		{
			if (machine == TargetMachine::I86) return std::nullopt;
			return machine == TargetMachine::X86 ? "_DllMainCRTStartup" : "DllMain";
		}
		if (options.output_kind == OutputKind::Driver)
		{
			if (machine == TargetMachine::I86) return std::nullopt;
			return machine == TargetMachine::X86 ? "_DriverEntry@8" : "DriverEntry";
		}
		if (options.subsystem == SubsystemMode::Gui)
		{
			return machine == TargetMachine::X86 ? "_WinMain@16" : "WinMain";
		}
		if (options.subsystem == SubsystemMode::Native)
		{
			if (machine == TargetMachine::I86) return std::nullopt;
			return machine == TargetMachine::X86 ? "_DriverEntry@8" : "DriverEntry";
		}
		return machine == TargetMachine::X86 ? "_main" : "main";
	}
}
