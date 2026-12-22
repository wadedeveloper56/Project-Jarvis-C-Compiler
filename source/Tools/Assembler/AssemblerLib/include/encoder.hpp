#pragma once

#include "diagnostics.hpp"
#include "isa_table.hpp"
#include "parser.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace assemblerlib
{
	enum class FixupKind : std::uint8_t
	{
		PcRelative8,
		PcRelative16,
		PcRelative32,
		Absolute8,
		Absolute16,
		Absolute32,
		Absolute64
	};

	struct EncodedFixup
	{
		std::size_t offset{};
		FixupKind kind{ FixupKind::PcRelative32 };
		std::uint8_t width{};
		std::uint8_t pc_bias{};
		std::string target_symbol;
		std::int64_t addend{};
		SourceLocation location;
	};

	struct EncoderOptions
	{
		std::uint8_t bitness{ 32 };
		CpuFeatureMask enabled_features{ feature_mask(CpuFeature::F8086) | feature_mask(CpuFeature::F186) |
			feature_mask(CpuFeature::F286) | feature_mask(CpuFeature::F386) | feature_mask(CpuFeature::F486) |
			feature_mask(CpuFeature::F586) | feature_mask(CpuFeature::F686) | feature_mask(CpuFeature::Mmx) |
			feature_mask(CpuFeature::K3D) | feature_mask(CpuFeature::Sse) | feature_mask(CpuFeature::Sse2) |
			feature_mask(CpuFeature::Sse3) | feature_mask(CpuFeature::Ssse3) | feature_mask(CpuFeature::Sse4_1) |
			feature_mask(CpuFeature::Sse4_2) | feature_mask(CpuFeature::Avx) | feature_mask(CpuFeature::Vmx) |
			feature_mask(CpuFeature::Cx16) |
			feature_mask(CpuFeature::X64) | feature_mask(CpuFeature::Priv) };
		std::unordered_map<std::string, std::uint64_t> symbols;
		std::unordered_set<std::string> relocation_symbols;
		std::uint64_t instruction_address{};
		std::uint16_t relative_size{};
		bool preserve_symbolic_fixups{};
	};

	struct EncodedInstruction
	{
		std::vector<std::uint8_t> bytes;
		std::vector<EncodedFixup> fixups;
		SourceLocation location;
	};

	struct EncoderResult
	{
		std::vector<EncodedInstruction> instructions;
		std::vector<std::uint8_t> bytes;
		std::vector<EncodedFixup> fixups;
	};

	class Encoder
	{
	public:
		Encoder(EncoderOptions options, DiagnosticEngine& diagnostics);
		EncoderResult encode(const AstNode& node);
		EncoderResult encode(const ParseResult& parse_result);
		bool encode_instruction(const AstNode& node, std::vector<std::uint8_t>& bytes);
		bool encode_instruction(const AstNode& node, std::vector<std::uint8_t>& bytes,
			std::vector<EncodedFixup>& fixups);

	private:
		EncoderOptions options_;
		DiagnosticEngine& diagnostics_;
	};
}
