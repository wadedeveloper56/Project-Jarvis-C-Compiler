#pragma once

#include "CompilerOptions.h"
#include "Tac.h"

#include <memory>
#include <string>

namespace compiler
{
	class MasmEmitter
	{
	public:
		virtual ~MasmEmitter() = default;
		[[nodiscard]] virtual bool emit(const TacModule& module, std::string& output,
			std::string& error) const = 0;
	};

	class Masm16Emitter final : public MasmEmitter
	{
	public:
		[[nodiscard]] bool emit(const TacModule& module, std::string& output,
			std::string& error) const override;
	};

	class Masm32Emitter final : public MasmEmitter
	{
	public:
		[[nodiscard]] bool emit(const TacModule& module, std::string& output,
			std::string& error) const override;
	};

	class Masm64Emitter final : public MasmEmitter
	{
	public:
		[[nodiscard]] bool emit(const TacModule& module, std::string& output,
			std::string& error) const override;
	};

	[[nodiscard]] std::unique_ptr<MasmEmitter> createMasmEmitter(TargetArch target);
}
