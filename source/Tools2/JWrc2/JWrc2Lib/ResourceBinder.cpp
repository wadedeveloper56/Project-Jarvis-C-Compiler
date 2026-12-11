#include "pch.h"
#include "ResourceBinder.h"

#include <memory>

namespace jwrc2
{
	namespace
	{
		bool has_range(std::span<const std::uint8_t> bytes, std::size_t offset, std::size_t length)
		{
			return offset <= bytes.size() && length <= bytes.size() - offset;
		}

		std::uint16_t read_word(std::span<const std::uint8_t> bytes, std::size_t offset)
		{
			return static_cast<std::uint16_t>(bytes[offset] | (static_cast<std::uint16_t>(bytes[offset + 1]) << 8));
		}

		std::uint32_t read_dword(std::span<const std::uint8_t> bytes, std::size_t offset)
		{
			return static_cast<std::uint32_t>(bytes[offset]) |
				(static_cast<std::uint32_t>(bytes[offset + 1]) << 8) |
				(static_cast<std::uint32_t>(bytes[offset + 2]) << 16) |
				(static_cast<std::uint32_t>(bytes[offset + 3]) << 24);
		}

		void append_word(std::vector<std::uint8_t>& bytes, std::uint16_t value)
		{
			bytes.push_back(static_cast<std::uint8_t>(value));
			bytes.push_back(static_cast<std::uint8_t>(value >> 8));
		}

		void append_dword(std::vector<std::uint8_t>& bytes, std::uint32_t value)
		{
			append_word(bytes, static_cast<std::uint16_t>(value));
			append_word(bytes, static_cast<std::uint16_t>(value >> 16));
		}

		void set_word(std::vector<std::uint8_t>& bytes, std::size_t offset, std::uint16_t value)
		{
			bytes[offset] = static_cast<std::uint8_t>(value);
			bytes[offset + 1] = static_cast<std::uint8_t>(value >> 8);
		}

		void set_dword(std::vector<std::uint8_t>& bytes, std::size_t offset, std::uint32_t value)
		{
			for (unsigned shift = 0; shift < 32; shift += 8)
				bytes[offset + shift / 8] = static_cast<std::uint8_t>(value >> shift);
		}

		bool align_up(std::size_t value, std::size_t alignment, std::size_t& aligned)
		{
			if (alignment == 0 || (alignment & (alignment - 1)) != 0 ||
				value > std::numeric_limits<std::size_t>::max() - (alignment - 1)) return false;
			aligned = (value + alignment - 1) & ~(alignment - 1);
			return true;
		}

		struct PeIdentifier
		{
			bool named = false;
			std::uint16_t ordinal = 0;
			std::u16string name;

			bool operator==(const PeIdentifier&) const = default;
		};

		struct PeResource
		{
			PeIdentifier type;
			PeIdentifier name;
			std::uint16_t language = 0;
			std::vector<std::uint8_t> data;
		};

		bool read_pe_identifier(
			std::span<const std::uint8_t> bytes,
			std::size_t& offset,
			PeIdentifier& identifier,
			std::size_t limit,
			std::string& error)
		{
			if (offset > limit || limit > bytes.size() || !has_range(bytes, offset, 2))
			{
				error = "truncated PE .res identifier";
				return false;
			}
			const std::uint16_t first = read_word(bytes, offset);
			if (first == 0xffff)
			{
				if (!has_range(bytes, offset, 4) || offset + 4 > limit)
				{
					error = "truncated PE .res ordinal";
					return false;
				}
				identifier.ordinal = read_word(bytes, offset + 2);
				offset += 4;
				return true;
			}
			identifier.named = true;
			while (offset + 2 <= limit)
			{
				const std::uint16_t character = read_word(bytes, offset);
				offset += 2;
				if (character == 0) return true;
				identifier.name.push_back(static_cast<char16_t>(character));
			}
			error = "unterminated PE .res UTF-16 identifier";
			return false;
		}

		bool parse_pe_resources(std::span<const std::uint8_t> bytes, std::vector<PeResource>& resources, std::string& error)
		{
			if (bytes.size() < 32 || read_dword(bytes, 0) != 0 || read_dword(bytes, 4) != 32 ||
				read_word(bytes, 8) != 0xffff || read_word(bytes, 10) != 0 ||
				read_word(bytes, 12) != 0xffff || read_word(bytes, 14) != 0)
			{
				error = "invalid PE .res null header";
				return false;
			}
			if (bytes.size() == 32)
			{
				error = "PE .res input contains no resource records";
				return false;
			}
			std::size_t offset = 32;
			while (offset < bytes.size())
			{
				if ((offset & 3U) != 0)
				{
					error = "misaligned PE .res record";
					return false;
				}
				if (!has_range(bytes, offset, 8))
				{
					error = "truncated PE .res record header";
					return false;
				}
				const std::uint32_t data_size = read_dword(bytes, offset);
				const std::uint32_t header_size = read_dword(bytes, offset + 4);
				if (header_size < 32 || !has_range(bytes, offset, header_size) || data_size > bytes.size() - offset - header_size)
				{
					error = "PE .res record exceeds input bounds";
					return false;
				}
				std::size_t field = offset + 8;
				PeResource resource;
				if (!read_pe_identifier(bytes, field, resource.type, offset + header_size, error) ||
					!read_pe_identifier(bytes, field, resource.name, offset + header_size, error)) return false;
				const std::size_t record_end = offset + header_size;
				if (!align_up(field, 4, field))
				{
					error = "invalid PE .res metadata alignment";
					return false;
				}
				if (field > record_end || record_end - field < 16)
				{
					error = "truncated PE .res metadata";
					return false;
				}
				resource.language = read_word(bytes, field + 6);
				const std::size_t data_offset = record_end;
				if (data_size > std::numeric_limits<std::size_t>::max() - data_offset)
				{
					error = "PE .res record data range overflows";
					return false;
				}
				resource.data.assign(bytes.begin() + static_cast<std::ptrdiff_t>(data_offset),
					bytes.begin() + static_cast<std::ptrdiff_t>(data_offset + data_size));
				resources.push_back(std::move(resource));
				std::size_t next = 0;
				if (!align_up(data_offset + data_size, 4, next) || next > bytes.size())
				{
					error = "invalid PE .res record alignment";
					return false;
				}
				offset = next;
			}
			return true;
		}

		struct PeDirectory;
		struct PeEntry
		{
			PeIdentifier identifier;
			PeDirectory* directory = nullptr;
			PeResource* resource = nullptr;
		};
		struct PeDirectory
		{
			std::vector<PeEntry> entries;
			std::uint32_t offset = 0;
		};

		PeDirectory* find_or_add_directory(PeDirectory& parent, const PeIdentifier& id, std::vector<std::unique_ptr<PeDirectory>>& owned)
		{
			for (PeEntry& entry : parent.entries)
				if (entry.identifier == id) return entry.directory;
			auto child = std::make_unique<PeDirectory>();
			PeDirectory* result = child.get();
			owned.push_back(std::move(child));
			parent.entries.push_back({ id, result, nullptr });
			return result;
		}
		void sort_directory(PeDirectory& directory)
		{
			std::sort(directory.entries.begin(), directory.entries.end(), [](const PeEntry& left, const PeEntry& right)
			{
				if (left.identifier.named != right.identifier.named) return left.identifier.named;
				if (left.identifier.named) return left.identifier.name < right.identifier.name;
				return left.identifier.ordinal < right.identifier.ordinal;
			});
			for (PeEntry& entry : directory.entries)
				if (entry.directory != nullptr) sort_directory(*entry.directory);
		}

		ResourceBindOutput bind_pe(
			std::span<const std::uint8_t> executable,
			std::span<const std::uint8_t> resource_file,
			bool pe64)
		{
			ResourceBindOutput result;
			std::vector<PeResource> resources;
			if (!parse_pe_resources(resource_file, resources, result.error)) return result;
			if (!has_range(executable, 0, 0x40) || read_word(executable, 0) != 0x5a4d)
			{
				result.error = "invalid or truncated MZ executable header";
				return result;
			}
			const std::uint32_t nt_offset = read_dword(executable, 0x3c);
			if (!has_range(executable, nt_offset, 24) || read_dword(executable, nt_offset) != 0x00004550)
			{
				result.error = "invalid or truncated PE signature/header";
				return result;
			}
			const std::uint16_t section_count = read_word(executable, nt_offset + 6);
			const std::uint16_t optional_size = read_word(executable, nt_offset + 20);
			const std::size_t optional = static_cast<std::size_t>(nt_offset) + 24;
			const std::size_t section_table = optional + optional_size;
			if (!has_range(executable, optional, optional_size) || !has_range(executable, section_table, static_cast<std::size_t>(section_count) * 40))
			{
				result.error = "PE optional header or section table exceeds input bounds";
				return result;
			}
			const std::uint16_t expected_magic = pe64 ? 0x20b : 0x10b;
			const std::size_t directories_offset = pe64 ? 112 : 96;
			const std::size_t directory_count_offset = pe64 ? 108 : 92;
			if (read_word(executable, optional) != expected_magic || optional_size < directories_offset + 24 ||
				read_dword(executable, optional + directory_count_offset) <= 2)
			{
				result.error = "PE optional-header architecture or resource directory is invalid";
				return result;
			}
			const std::uint32_t existing_resource_rva = read_dword(executable, optional + directories_offset + 16);
			const std::uint32_t existing_resource_size = read_dword(executable, optional + directories_offset + 20);
			if (existing_resource_rva != 0 && existing_resource_size != 0)
			{
				result.error = "binding over an existing PE resource directory is not supported";
				return result;
			}
			const std::uint32_t section_alignment = read_dword(executable, optional + 32);
			const std::uint32_t file_alignment = read_dword(executable, optional + 36);
			if (section_alignment == 0 || file_alignment < 0x200 || file_alignment > 0x10000 ||
				(section_alignment & (section_alignment - 1)) != 0 || (file_alignment & (file_alignment - 1)) != 0 ||
				section_alignment < file_alignment)
			{
				result.error = "PE section/file alignment is invalid";
				return result;
			}
			if (section_count == 0xffff)
			{
				result.error = "PE section count cannot be incremented";
				return result;
			}
			const std::size_t new_header = section_table + static_cast<std::size_t>(section_count) * 40;
			const std::uint32_t headers_size = read_dword(executable, optional + 60);
			if (new_header > std::numeric_limits<std::size_t>::max() - 40 ||
				!has_range(executable, new_header, 40) || new_header + 40 > headers_size)
			{
				result.error = "PE headers have no room for an additional section header";
				return result;
			}
			std::uint32_t max_virtual_end = 0;
			for (std::size_t index = 0; index < section_count; ++index)
			{
				const std::size_t header = section_table + index * 40;
				const std::uint32_t virtual_size = read_dword(executable, header + 8);
				const std::uint32_t virtual_address = read_dword(executable, header + 12);
				const std::uint32_t raw_size = read_dword(executable, header + 16);
				const std::uint32_t raw_pointer = read_dword(executable, header + 20);
				if (virtual_size > std::numeric_limits<std::uint32_t>::max() - virtual_address ||
					raw_size > std::numeric_limits<std::uint32_t>::max() - raw_pointer)
				{
					result.error = "PE section range overflows 32-bit address space";
					return result;
				}
				if (raw_size != 0 && !has_range(executable, raw_pointer, raw_size))
				{
					result.error = "PE section raw data exceeds executable bounds";
					return result;
				}
				max_virtual_end = std::max(max_virtual_end, virtual_address + std::max(virtual_size, raw_size));
			}

			PeDirectory root;
			std::vector<std::unique_ptr<PeDirectory>> owned;
			for (PeResource& resource : resources)
			{
				PeDirectory* type = find_or_add_directory(root, resource.type, owned);
				PeDirectory* name = find_or_add_directory(*type, resource.name, owned);
				for (const PeEntry& entry : name->entries)
				{
					if (entry.identifier.ordinal == resource.language && !entry.identifier.named)
					{
						result.error = "duplicate PE resource type/name/language entry";
						return result;
					}
				}
				PeIdentifier language;
				language.ordinal = resource.language;
				name->entries.push_back({ language, nullptr, &resource });
			}
			sort_directory(root);

			std::size_t cursor = 0;
			std::vector<PeDirectory*> directories{ &root };
			for (std::size_t index = 0; index < directories.size(); ++index)
			{
				PeDirectory* directory = directories[index];
				if (directory->entries.size() > 0xffff)
				{
					result.error = "PE resource directory contains too many entries";
					return result;
				}
				directory->offset = static_cast<std::uint32_t>(cursor);
				const std::size_t directory_bytes = 16 + directory->entries.size() * 8;
				if (directory_bytes > 0x7fffffffU - cursor)
				{
					result.error = "PE resource directory tree exceeds supported bounds";
					return result;
				}
				cursor += directory_bytes;
				for (PeEntry& entry : directory->entries) if (entry.directory != nullptr) directories.push_back(entry.directory);
			}
			std::vector<std::pair<PeEntry*, std::uint32_t>> named_entries;
			for (PeDirectory* directory : directories)
				for (PeEntry& entry : directory->entries)
					if (entry.identifier.named) named_entries.emplace_back(&entry, 0);
			for (auto& [entry, name_offset] : named_entries)
			{
				if (entry->identifier.name.size() > 0x7fff || cursor > 0x7fffffffU)
				{
					result.error = "PE resource name or directory exceeds supported bounds";
					return result;
				}
				name_offset = static_cast<std::uint32_t>(cursor);
				const std::size_t name_bytes = 2 + entry->identifier.name.size() * 2;
				if (name_bytes > 0x7fffffffU - cursor)
				{
					result.error = "PE resource names exceed supported bounds";
					return result;
				}
				cursor += name_bytes;
			}
			std::vector<std::pair<PeEntry*, std::uint32_t>> data_entries;
			for (PeDirectory* directory : directories)
				for (PeEntry& entry : directory->entries)
					if (entry.resource != nullptr) data_entries.emplace_back(&entry, 0);
					else if (entry.directory == nullptr)
					{
						result.error = "invalid PE resource tree leaf";
						return result;
					}
			std::vector<std::uint32_t> data_offsets;
			for (auto& [entry, data_offset] : data_entries)
			{
				(void)entry;
				if (!align_up(cursor, 4, cursor))
				{
					result.error = "PE resource data-entry alignment overflow";
					return result;
				}
				if (cursor > 0x7fffffffU - 16)
				{
					result.error = "PE resource data-entry table exceeds supported bounds";
					return result;
				}
				data_offset = static_cast<std::uint32_t>(cursor);
				cursor += 16;
			}
			if (!align_up(cursor, 4, cursor))
			{
				result.error = "PE resource data alignment overflow";
				return result;
			}
			data_offsets.reserve(data_entries.size());
			for (const auto& [entry, ignored] : data_entries)
			{
				(void)ignored;
				data_offsets.push_back(static_cast<std::uint32_t>(cursor));
				if (entry->resource->data.size() > std::numeric_limits<std::size_t>::max() - cursor)
				{
					result.error = "PE resource section size overflow";
					return result;
				}
				cursor += entry->resource->data.size();
				if (!align_up(cursor, 4, cursor))
				{
					result.error = "PE resource payload alignment overflow";
					return result;
				}
			}
			if (cursor > 0x7fffffffU)
			{
				result.error = "PE resource section exceeds 32-bit size";
				return result;
			}
			std::size_t virtual_address = 0;
			std::size_t raw_pointer = 0;
			std::size_t raw_size = 0;
			std::size_t image_size = 0;
			if (!align_up(max_virtual_end, section_alignment, virtual_address) ||
				!align_up(executable.size(), file_alignment, raw_pointer) ||
				!align_up(cursor, file_alignment, raw_size) ||
				virtual_address > std::numeric_limits<std::size_t>::max() - cursor ||
				!align_up(virtual_address + cursor, section_alignment, image_size) ||
				virtual_address > 0xffffffffU || raw_pointer > 0xffffffffU || raw_size > 0xffffffffU ||
				image_size > 0xffffffffU || raw_pointer > std::numeric_limits<std::size_t>::max() - raw_size)
			{
				result.error = "PE resource section address or size overflows";
				return result;
			}
			std::vector<std::uint8_t> section(cursor, 0);
			for (PeDirectory* directory : directories)
			{
				std::size_t named_count = 0;
				for (const PeEntry& entry : directory->entries) if (entry.identifier.named) ++named_count;
				const std::size_t header = directory->offset;
				set_word(section, header + 12, static_cast<std::uint16_t>(named_count));
				set_word(section, header + 14, static_cast<std::uint16_t>(directory->entries.size() - named_count));
				std::size_t entry_index = 0;
				for (PeEntry& entry : directory->entries)
				{
					const std::size_t entry_offset = header + 16 + entry_index++ * 8;
					std::uint32_t identifier = entry.identifier.named ? 0x80000000U : entry.identifier.ordinal;
					if (entry.identifier.named)
					{
						const auto found = std::find_if(named_entries.begin(), named_entries.end(), [&entry](const auto& item)
						{
							return item.first == &entry;
						});
						identifier |= found->second;
					}
					set_dword(section, entry_offset, identifier);
					std::uint32_t target = 0;
					if (entry.directory != nullptr) target = 0x80000000U | entry.directory->offset;
					else
					{
						const auto found = std::find_if(data_entries.begin(), data_entries.end(), [&entry](const auto& item)
						{
							return item.first == &entry;
						});
						target = found->second;
					}
					set_dword(section, entry_offset + 4, target);
				}
			}
			for (const auto& [entry, name_offset] : named_entries)
			{
				set_word(section, name_offset, static_cast<std::uint16_t>(entry->identifier.name.size()));
				for (std::size_t index = 0; index < entry->identifier.name.size(); ++index)
					set_word(section, name_offset + 2 + index * 2, entry->identifier.name[index]);
			}
			for (std::size_t index = 0; index < data_entries.size(); ++index)
			{
				PeEntry* entry = data_entries[index].first;
				const std::size_t entry_offset = data_entries[index].second;
				const std::size_t payload_offset = data_offsets[index];
				set_dword(section, entry_offset, static_cast<std::uint32_t>(virtual_address + payload_offset));
				set_dword(section, entry_offset + 4, static_cast<std::uint32_t>(entry->resource->data.size()));
				set_dword(section, entry_offset + 8, 0);
				set_dword(section, entry_offset + 12, 0);
				std::copy(entry->resource->data.begin(), entry->resource->data.end(), section.begin() + static_cast<std::ptrdiff_t>(payload_offset));
			}
			const std::size_t max_output_size = std::vector<std::uint8_t>{}.max_size();
			if (raw_pointer > max_output_size - raw_size)
			{
				result.error = "PE output file size exceeds addressable bounds";
				return result;
			}
			result.bytes.assign(executable.begin(), executable.end());
			result.bytes.resize(raw_pointer, 0);
			result.bytes.insert(result.bytes.end(), section.begin(), section.end());
			result.bytes.resize(raw_pointer + raw_size, 0);
			const std::size_t section_header = new_header;
			const char section_name[8] = { '.', 'r', 's', 'r', 'c', 0, 0, 0 };
			std::copy(std::begin(section_name), std::end(section_name), result.bytes.begin() + static_cast<std::ptrdiff_t>(section_header));
			set_dword(result.bytes, section_header + 8, static_cast<std::uint32_t>(cursor));
			set_dword(result.bytes, section_header + 12, static_cast<std::uint32_t>(virtual_address));
			set_dword(result.bytes, section_header + 16, static_cast<std::uint32_t>(raw_size));
			set_dword(result.bytes, section_header + 20, static_cast<std::uint32_t>(raw_pointer));
			set_dword(result.bytes, section_header + 36, 0x40000040);
			set_word(result.bytes, nt_offset + 6, static_cast<std::uint16_t>(section_count + 1));
			set_dword(result.bytes, optional + 56, static_cast<std::uint32_t>(std::max<std::size_t>(
				read_dword(executable, optional + 56), image_size)));
			set_dword(result.bytes, optional + 64, 0);
			set_dword(result.bytes, optional + directories_offset + 16, static_cast<std::uint32_t>(virtual_address));
			set_dword(result.bytes, optional + directories_offset + 20, static_cast<std::uint32_t>(cursor));
			return result;
		}

		struct NeResource
		{
			std::vector<std::uint8_t> type;
			std::vector<std::uint8_t> name;
			std::uint16_t flags = 0;
			std::vector<std::uint8_t> data;
		};

		bool read_ne_identifier(
			std::span<const std::uint8_t> bytes,
			std::size_t& offset,
			std::vector<std::uint8_t>& identifier,
			std::string& error)
		{
			if (!has_range(bytes, offset, 1))
			{
				error = "truncated NE .res identifier";
				return false;
			}
			const std::uint8_t first = bytes[offset++];
			if (first == 0xff)
			{
				if (!has_range(bytes, offset, 2))
				{
					error = "truncated NE .res ordinal";
					return false;
				}
				identifier.push_back(0x80);
				identifier.push_back(bytes[offset++]);
				identifier.push_back(bytes[offset++]);
				return true;
			}

			identifier.push_back(0);
			if (first == 0) return true;
			identifier.push_back(first);
			while (offset < bytes.size())
			{
				const std::uint8_t character = bytes[offset++];
				if (character == 0) return true;
				identifier.push_back(character);
			}
			error = "unterminated NE .res identifier";
			return false;
		}

		bool parse_ne_resources(std::span<const std::uint8_t> bytes, std::vector<NeResource>& resources, std::string& error)
		{
			if (bytes.empty())
			{
				error = "NE .res input contains no resource records";
				return false;
			}
			std::size_t offset = 0;
			while (offset < bytes.size())
			{
				NeResource resource;
				if (!read_ne_identifier(bytes, offset, resource.type, error) ||
					!read_ne_identifier(bytes, offset, resource.name, error)) return false;
				if (!has_range(bytes, offset, 6))
				{
					error = "truncated NE .res record header";
					return false;
				}
				resource.flags = read_word(bytes, offset);
				offset += 2;
				const std::uint32_t data_size = read_dword(bytes, offset);
				offset += 4;
				if (!has_range(bytes, offset, data_size))
				{
					error = "NE .res record data exceeds input bounds";
					return false;
				}
				resource.data.assign(bytes.begin() + static_cast<std::ptrdiff_t>(offset),
					bytes.begin() + static_cast<std::ptrdiff_t>(offset + data_size));
				offset += data_size;
				resources.push_back(std::move(resource));
			}
			return true;
		}

		ResourceBindOutput bind_ne(
			std::span<const std::uint8_t> executable,
			std::span<const std::uint8_t> resource_file)
		{
			ResourceBindOutput result;
			std::vector<NeResource> resources;
			if (!parse_ne_resources(resource_file, resources, result.error)) return result;
			if (!has_range(executable, 0, 0x40) || read_word(executable, 0) != 0x5a4d)
			{
				result.error = "invalid or truncated MZ executable header";
				return result;
			}
			const std::uint32_t ne_offset = read_dword(executable, 0x3c);
			if (!has_range(executable, ne_offset, 0x40) || read_word(executable, ne_offset) != 0x454e)
			{
				result.error = "invalid or truncated NE executable header";
				return result;
			}
			const std::uint16_t alignment_shift = read_word(executable, ne_offset + 0x32);
			if (alignment_shift > 15)
			{
				result.error = "NE resource alignment shift exceeds supported range";
				return result;
			}
			const std::uint32_t alignment = std::uint32_t{ 1 } << alignment_shift;
			if (resources.size() > 0xffff)
			{
				result.error = "NE resource table contains too many entries";
				return result;
			}
			std::size_t table_offset = 0;
			if (!align_up(executable.size(), 2, table_offset))
			{
				result.error = "NE resource table offset overflow";
				return result;
			}
			if (table_offset < ne_offset || table_offset - ne_offset > 0xffff)
			{
				result.error = "NE resource table offset exceeds 16-bit range";
				return result;
			}

			struct TypeEntry
			{
				std::vector<std::uint8_t> identifier;
				std::vector<std::size_t> resource_indices;
			};
			std::vector<TypeEntry> types;
			for (std::size_t resource_index = 0; resource_index < resources.size(); ++resource_index)
			{
				const auto& identifier = resources[resource_index].type;
				auto found = std::find_if(types.begin(), types.end(), [&identifier](const TypeEntry& entry)
				{
					return entry.identifier == identifier;
				});
				if (found == types.end())
				{
					types.push_back({ identifier, {} });
					found = std::prev(types.end());
				}
				found->resource_indices.push_back(resource_index);
			}

			std::size_t name_bytes = 0;
			for (const TypeEntry& type : types)
			{
				if ((type.identifier.front() & 0x80U) == 0)
				{
					if (type.identifier.size() > 256)
					{
						result.error = "NE resource type names cannot exceed 255 bytes";
						return result;
					}
					name_bytes += type.identifier.size();
				}
			}
			for (const NeResource& resource : resources)
			{
				if ((resource.name.front() & 0x80U) == 0)
				{
					if (resource.name.size() > 255)
					{
						result.error = "NE resource names cannot exceed 255 bytes";
						return result;
					}
					name_bytes += resource.name.size();
				}
			}
			if (types.size() > 0xffff || resources.size() > 0xffff)
			{
				result.error = "NE resource table contains too many entries";
				return result;
			}
			const std::size_t fixed_table_size = 2 + types.size() * 8 + resources.size() * 12 + 2;
			if (fixed_table_size > 0xffff || name_bytes > 0xffff - fixed_table_size)
			{
				result.error = "NE resource table exceeds 16-bit offset range";
				return result;
			}
			std::size_t next_name_offset = fixed_table_size;
			std::vector<std::uint16_t> type_ids;
			for (const TypeEntry& type : types)
			{
				if (type.resource_indices.size() > 0xffff)
				{
					result.error = "NE resource type has too many entries";
					return result;
				}
				const bool ordinal = (type.identifier.front() & 0x80U) != 0;
				const std::uint16_t type_id = ordinal
					? static_cast<std::uint16_t>(0x8000U | read_word(type.identifier, 1))
					: static_cast<std::uint16_t>(next_name_offset);
				type_ids.push_back(type_id);
				if (!ordinal)
				{
					if (type.identifier.size() - 1 > 255)
					{
						result.error = "NE resource type names cannot exceed 255 bytes";
						return result;
					}
					next_name_offset += type.identifier.size();
				}
			}
			std::size_t resource_name_offset = next_name_offset;
			const std::size_t table_size = fixed_table_size + name_bytes;
			if (table_offset - ne_offset > 0xffff || table_size > 0xffff || table_size > 0xffff - (table_offset - ne_offset))
			{
				result.error = "NE resource table offset exceeds 16-bit range";
				return result;
			}
			std::vector<std::uint8_t> table;
			std::vector<std::size_t> payload_offsets(resources.size());
			std::size_t payload_cursor = table_offset + table_size;
			for (const TypeEntry& type : types)
			{
				for (const std::size_t resource_index : type.resource_indices)
				{
					payload_cursor = (payload_cursor + alignment - 1) & ~(static_cast<std::size_t>(alignment) - 1);
					payload_offsets[resource_index] = payload_cursor;
					if (resources[resource_index].data.size() > std::numeric_limits<std::size_t>::max() - payload_cursor)
					{
						result.error = "NE resource data exceeds addressable file range";
						return result;
					}
					payload_cursor += resources[resource_index].data.size();
				}
			}
			append_word(table, alignment_shift);
			std::size_t name_offset = resource_name_offset;
			for (std::size_t type_index = 0; type_index < types.size(); ++type_index)
			{
				const TypeEntry& type = types[type_index];
				append_word(table, type_ids[type_index]);
				append_word(table, static_cast<std::uint16_t>(type.resource_indices.size()));
				append_dword(table, 0);
				for (const std::size_t resource_index : type.resource_indices)
				{
					const NeResource& resource = resources[resource_index];
					const std::size_t aligned_offset = payload_offsets[resource_index];
					const std::size_t resource_units = resource.data.size() / alignment + (resource.data.size() % alignment != 0 ? 1 : 0);
					if (aligned_offset / alignment > 0xffff || resource_units > 0xffff ||
						aligned_offset > std::numeric_limits<std::size_t>::max() - resource.data.size())
					{
						result.error = "NE resource data exceeds 16-bit aligned range";
						return result;
					}
					append_word(table, static_cast<std::uint16_t>(aligned_offset / alignment));
					append_word(table, static_cast<std::uint16_t>(resource_units));
					append_word(table, resource.flags);
					if ((resource.name.front() & 0x80U) != 0)
						append_word(table, static_cast<std::uint16_t>(0x8000U | read_word(resource.name, 1)));
					else
					{
						append_word(table, static_cast<std::uint16_t>(name_offset));
						name_offset += resource.name.size();
					}
					append_word(table, 0);
					append_word(table, 0);
				}
			}
			append_word(table, 0);
			for (const TypeEntry& type : types)
			{
				if ((type.identifier.front() & 0x80U) == 0)
				{
					table.push_back(static_cast<std::uint8_t>(type.identifier.size() - 1));
					table.insert(table.end(), type.identifier.begin() + 1, type.identifier.end());
				}
			}
			for (const TypeEntry& type : types)
			{
				for (const std::size_t resource_index : type.resource_indices)
				{
					const NeResource& resource = resources[resource_index];
					if ((resource.name.front() & 0x80U) == 0)
					{
						table.push_back(static_cast<std::uint8_t>(resource.name.size() - 1));
						table.insert(table.end(), resource.name.begin() + 1, resource.name.end());
					}
				}
			}
			if (table.size() != table_size)
			{
				result.error = "internal NE resource table size mismatch";
				return result;
			}
			result.bytes.assign(executable.begin(), executable.end());
			result.bytes.resize(table_offset, 0);
			result.bytes.insert(result.bytes.end(), table.begin(), table.end());
			for (const TypeEntry& type : types)
			{
				for (const std::size_t resource_index : type.resource_indices)
				{
					const NeResource& resource = resources[resource_index];
					const std::size_t aligned_offset = payload_offsets[resource_index];
					if (aligned_offset < result.bytes.size())
					{
						result.error = "internal NE resource payload offset regression";
						result.bytes.clear();
						return result;
					}
					result.bytes.resize(aligned_offset, 0);
					result.bytes.insert(result.bytes.end(), resource.data.begin(), resource.data.end());
				}
			}
			const std::uint16_t relative_table_offset = static_cast<std::uint16_t>(table_offset - ne_offset);
			result.bytes[ne_offset + 0x24] = static_cast<std::uint8_t>(relative_table_offset);
			result.bytes[ne_offset + 0x25] = static_cast<std::uint8_t>(relative_table_offset >> 8);
			return result;
		}
	}

	ResourceBindOutput bind_resources(
		Target target,
		std::span<const std::uint8_t> executable,
		std::span<const std::uint8_t> resource_file)
	{
		if (target == Target::ne) return bind_ne(executable, resource_file);
		if (target == Target::pe32) return bind_pe(executable, resource_file, false);
		return bind_pe(executable, resource_file, true);
	}
}
