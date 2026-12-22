#include "compiler/SourceManager.h"

#include <algorithm>
#include <fstream>
#include <iterator>

namespace compiler
{
	SourceLocation MappedSource::locationAt(std::size_t offset) const noexcept
	{
		if (origins.empty())
		{
			return {};
		}
		return origins[std::min(offset, origins.size() - 1)];
	}

	SourceFileId SourceManager::addSource(const std::filesystem::path& path, std::string_view source)
	{
		SourceFile file;
		file.path = path;
		file.contents.assign(source);
		file.lineStarts.push_back(0);

		for (std::size_t offset = 0; offset < file.contents.size(); ++offset)
		{
			if (file.contents[offset] == '\n' && offset + 1 <= UINT32_MAX)
			{
				file.lineStarts.push_back(static_cast<std::uint32_t>(offset + 1));
			}
		}

		if (files_.size() >= UINT32_MAX)
		{
			return {};
		}

		const auto id = SourceFileId{ static_cast<std::uint32_t>(files_.size()) };
		files_.push_back(std::move(file));
		return id;
	}

	SourceFileId SourceManager::addSourceBytes(const std::filesystem::path& path, std::span<const char> source)
	{
		const auto view = source.empty() ? std::string_view{} : std::string_view(source.data(), source.size());
		return addSource(path, view);
	}

	std::optional<SourceFileId> SourceManager::loadFile(const std::filesystem::path& path)
	{
		std::ifstream input(path, std::ios::binary);
		if (!input)
		{
			return std::nullopt;
		}

		const std::string contents{ std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>() };
		return addSource(path, std::string_view(contents));
	}

	std::string_view SourceManager::contents(SourceFileId file) const noexcept
	{
		const auto* source = find(file);
		return source == nullptr ? std::string_view{} : std::string_view(source->contents);
	}

	MappedSource SourceManager::makeMappedSource(SourceFileId file) const
	{
		MappedSource mapped;
		const auto source = contents(file);
		mapped.text.assign(source);
		mapped.origins.reserve(source.size() + 1);
		for (std::size_t offset = 0; offset <= source.size(); ++offset)
		{
			mapped.origins.push_back({ file, static_cast<std::uint32_t>(offset) });
		}
		return mapped;
	}

	const std::filesystem::path* SourceManager::path(SourceFileId file) const noexcept
	{
		const auto* source = find(file);
		return source == nullptr ? nullptr : &source->path;
	}

	SourcePosition SourceManager::position(SourceLocation location) const noexcept
	{
		const auto* source = find(location.file);
		if (source == nullptr || source->lineStarts.empty())
		{
			return {};
		}

		const auto offset = std::min<std::size_t>(location.offset, source->contents.size());
		const auto line = std::upper_bound(source->lineStarts.begin(), source->lineStarts.end(), offset);
		const auto lineIndex = static_cast<std::size_t>(std::distance(source->lineStarts.begin(), line) - 1);
		const auto column = offset - source->lineStarts[lineIndex] + 1;
		return { static_cast<std::uint32_t>(lineIndex + 1), static_cast<std::uint32_t>(column) };
	}

	std::string_view SourceManager::lineText(SourceLocation location) const noexcept
	{
		const auto* source = find(location.file);
		if (source == nullptr || source->lineStarts.empty())
		{
			return {};
		}

		const auto positionInfo = position(location);
		const auto lineIndex = static_cast<std::size_t>(positionInfo.line - 1);
		const auto begin = static_cast<std::size_t>(source->lineStarts[lineIndex]);
		auto end = lineIndex + 1 < source->lineStarts.size()
			? static_cast<std::size_t>(source->lineStarts[lineIndex + 1])
			: source->contents.size();

		if (end > begin && source->contents[end - 1] == '\n')
		{
			--end;
		}
		if (end > begin && source->contents[end - 1] == '\r')
		{
			--end;
		}
		return std::string_view(source->contents).substr(begin, end - begin);
	}

	const SourceManager::SourceFile* SourceManager::find(SourceFileId file) const noexcept
	{
		if (file.value >= files_.size())
		{
			return nullptr;
		}
		return &files_[file.value];
	}
}
