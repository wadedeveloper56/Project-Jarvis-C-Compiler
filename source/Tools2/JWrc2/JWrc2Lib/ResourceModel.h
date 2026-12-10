#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace jwrc2
{
	struct SourceLocation
	{
		std::filesystem::path file;
		std::size_t line = 1;
		std::size_t column = 1;
	};

	struct Diagnostic
	{
		SourceLocation location;
		std::string message;
	};

	using ResourceIdentifier = std::variant<std::uint16_t, std::string>;

	struct ResourceMetadata
	{
		std::uint16_t language_id = 0;
		std::uint16_t memory_flags = 0x1030;
		std::uint32_t data_version = 0;
		std::uint32_t version = 0;
		std::uint32_t characteristics = 0;
	};

	enum class RawElementWidth
	{
		word,
		dword
	};

	struct RawDataElement
	{
		std::variant<std::int64_t, std::string> value;
		RawElementWidth width = RawElementWidth::word;
		bool wide_string = false;
	};

	struct FileResource
	{
		std::filesystem::path path;
	};

	struct RawResource
	{
		std::vector<RawDataElement> elements;
	};

	enum class MenuItemKind
	{
		item,
		popup,
		separator
	};

	struct MenuItem
	{
		MenuItemKind kind = MenuItemKind::item;
		std::string text;
		std::uint32_t command_id = 0;
		std::uint32_t flags = 0;
		std::vector<MenuItem> children;
	};

	struct MenuResource
	{
		bool extended = false;
		std::vector<MenuItem> items;
	};

	struct DialogFont
	{
		std::uint16_t point_size = 0;
		std::string face;
		std::optional<std::uint16_t> weight;
		std::optional<std::uint8_t> italic;
		std::optional<std::uint8_t> character_set;
	};

	struct DialogControl
	{
		std::string class_name;
		std::string text;
		std::uint32_t id = 0;
		std::int32_t x = 0;
		std::int32_t y = 0;
		std::int32_t width = 0;
		std::int32_t height = 0;
		std::uint32_t style = 0;
		std::uint32_t extended_style = 0;
		std::vector<RawDataElement> creation_data;
	};

	struct DialogResource
	{
		bool extended = false;
		std::int32_t x = 0;
		std::int32_t y = 0;
		std::int32_t width = 0;
		std::int32_t height = 0;
		std::uint32_t style = 0;
		std::uint32_t extended_style = 0;
		std::uint32_t help_id = 0;
		std::string caption;
		std::optional<ResourceIdentifier> menu;
		std::optional<ResourceIdentifier> window_class;
		std::optional<DialogFont> font;
		std::vector<DialogControl> controls;
	};

	struct StringTableEntry
	{
		std::uint16_t id = 0;
		std::string text;
	};

	struct StringTableResource
	{
		std::vector<StringTableEntry> entries;
	};

	struct AcceleratorEntry
	{
		std::variant<std::uint16_t, std::string> key;
		std::uint16_t command_id = 0;
		std::uint16_t flags = 0;
	};

	struct AcceleratorTable
	{
		std::vector<AcceleratorEntry> entries;
	};

	struct VersionNode
	{
		std::string key;
		bool text_value = false;
		std::vector<std::uint32_t> numeric_values;
		std::string string_value;
		std::vector<VersionNode> children;
	};

	struct VersionInfoResource
	{
		std::array<std::uint32_t, 13> fixed_file_info{};
		std::vector<VersionNode> children;
	};

	using ResourcePayload = std::variant<
		FileResource,
		RawResource,
		MenuResource,
		DialogResource,
		StringTableResource,
		AcceleratorTable,
		VersionInfoResource>;

	struct ResourceDefinition
	{
		ResourceIdentifier type;
		ResourceIdentifier name;
		ResourceMetadata metadata;
		ResourcePayload payload;
		SourceLocation location;
	};

	struct ResourceDocument
	{
		std::vector<ResourceDefinition> resources;
	};

	struct PreprocessOutput
	{
		std::string text;
		std::vector<SourceLocation> line_locations;
		std::vector<Diagnostic> diagnostics;

		[[nodiscard]] bool succeeded() const noexcept
		{
			return diagnostics.empty();
		}
	};

	struct ResourceParseOutput
	{
		ResourceDocument document;
		std::vector<Diagnostic> diagnostics;

		[[nodiscard]] bool succeeded() const noexcept
		{
			return diagnostics.empty();
		}
	};
}
