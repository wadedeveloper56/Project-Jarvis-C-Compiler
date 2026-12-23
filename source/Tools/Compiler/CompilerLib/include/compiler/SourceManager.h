#pragma once

#include <cstdint>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace compiler
{
	struct SourceFileId
	{
		std::uint32_t value{ UINT32_MAX };

		friend bool operator==(SourceFileId, SourceFileId) = default;
	};

	struct SourceLocation
	{
		SourceFileId file;
		std::uint32_t offset{};
	};

	struct SourcePosition
	{
		std::uint32_t line{ 1 };
		std::uint32_t column{ 1 };
	};

	struct MappedSource
	{
		std::string text;
		std::vector<SourceLocation> origins;

		[[nodiscard]] SourceLocation locationAt(std::size_t offset) const noexcept;
	};

	class SourceManager
	{
	public:
		[[nodiscard]] SourceFileId addSource(const std::filesystem::path& path, std::string_view source);
		[[nodiscard]] SourceFileId addSourceBytes(const std::filesystem::path& path, std::span<const char> source);
		[[nodiscard]] std::optional<SourceFileId> loadFile(const std::filesystem::path& path);

		[[nodiscard]] std::string_view contents(SourceFileId file) const noexcept;
		[[nodiscard]] MappedSource makeMappedSource(SourceFileId file) const;
		[[nodiscard]] const std::filesystem::path* path(SourceFileId file) const noexcept;
		[[nodiscard]] SourcePosition position(SourceLocation location) const noexcept;
		[[nodiscard]] std::string_view lineText(SourceLocation location) const noexcept;

	private:
		struct SourceFile
		{
			std::filesystem::path path;
			std::string contents;
			std::vector<std::uint32_t> lineStarts;
		};

		[[nodiscard]] const SourceFile* find(SourceFileId file) const noexcept;
		std::vector<SourceFile> files_;
	};
}
