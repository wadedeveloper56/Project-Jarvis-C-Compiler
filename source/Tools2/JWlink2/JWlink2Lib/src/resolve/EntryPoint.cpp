#include "pch.h"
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
			return machine == TargetMachine::X86 ? "_WinMain@16" : "WinMain";
		if (options.subsystem == SubsystemMode::Native)
		{
			if (machine == TargetMachine::I86) return std::nullopt;
			return machine == TargetMachine::X86 ? "_DriverEntry@8" : "DriverEntry";
		}
		return machine == TargetMachine::X86 ? "_main" : "main";
	}

	std::vector<std::string> infer_entry_point_candidates(const LinkOptions& options, TargetMachine machine)
	{
		if (options.entry_symbol) return {*options.entry_symbol};
		if (machine == TargetMachine::I86)
		{
			if (options.output_kind == OutputKind::Dll || options.output_kind == OutputKind::Driver || options.subsystem == SubsystemMode::Native) return {};
			return {options.subsystem == SubsystemMode::Gui ? "WinMain" : "main"};
		}
		if (options.output_kind == OutputKind::Dll)
		{
			return machine == TargetMachine::X86
				? std::vector<std::string>{"_DllMainCRTStartup", "DllMain"}
				: std::vector<std::string>{"DllMain"};
		}
		if (options.output_kind == OutputKind::Driver)
		{
			return machine == TargetMachine::X86
				? std::vector<std::string>{"GsDriverEntry", "_DriverEntry@8", "DriverEntry", "_DriverProc@8", "DriverProc"}
				: std::vector<std::string>{"GsDriverEntry", "DriverEntry", "DriverProc"};
		}
		if (options.subsystem == SubsystemMode::Gui)
		{
			return machine == TargetMachine::X86
				? std::vector<std::string>{"WinMainCRTStartup", "wWinMainCRTStartup", "_WinMain@16", "WinMain", "wWinMain"}
				: std::vector<std::string>{"WinMainCRTStartup", "wWinMainCRTStartup", "WinMain", "wWinMain"};
		}
		if (options.subsystem == SubsystemMode::Native)
		{
			return machine == TargetMachine::X86
				? std::vector<std::string>{"GsDriverEntry", "_DriverEntry@8", "DriverEntry", "_DriverProc@8", "DriverProc"}
				: std::vector<std::string>{"GsDriverEntry", "DriverEntry", "DriverProc"};
		}
		return machine == TargetMachine::X86
			? std::vector<std::string>{"mainCRTStartup", "wmainCRTStartup", "_main", "main", "_wmain", "wmain"}
			: std::vector<std::string>{"mainCRTStartup", "wmainCRTStartup", "main", "wmain"};
	}
}
