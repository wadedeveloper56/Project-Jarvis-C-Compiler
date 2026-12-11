#include "pch.h"
#include "ResourceWriter.h"

#include <map>

namespace jwrc2
{
	namespace
	{
		class Writer
		{
		public:
			Writer(Target target, const std::filesystem::path& input_path) : target_(target), input_path_(input_path)
			{
			}

			ResourceWriteOutput run(const ResourceDocument& document)
			{
				for (const ResourceDefinition& resource : document.resources)
				{
					const auto* type = std::get_if<std::uint16_t>(&resource.type);
					const auto* name = std::get_if<std::uint16_t>(&resource.name);
					if (type == nullptr || name == nullptr) continue;
					const bool is_container = std::holds_alternative<FileResource>(resource.payload);
					if (*type == 3 && !is_container) used_icon_ids_.push_back(*name);
					if (*type == 1 && !is_container) used_cursor_ids_.push_back(*name);
				}
				if (target_ != Target::ne)
				{
					write_dword(0);
					write_dword(32);
					write_word(0xffff);
					write_word(0);
					write_word(0xffff);
					write_word(0);
					write_dword(0);
					write_word(0);
					write_word(0);
					write_dword(0);
					write_dword(0);
				}
				for (const ResourceDefinition& resource : document.resources)
				{
					if (const auto* strings = std::get_if<StringTableResource>(&resource.payload))
					{
						write_string_table(resource, *strings);
						continue;
					}
					if (const auto* file = std::get_if<FileResource>(&resource.payload))
					{
						const auto* type = std::get_if<std::uint16_t>(&resource.type);
						if (type != nullptr && (*type == 1 || *type == 3))
						{
							write_icon_cursor(resource, *file, *type == 3);
							continue;
						}
					}
					std::vector<std::uint8_t> data;
					if (!make_payload(resource, data)) continue;
					if (target_ == Target::ne) write_ne_record(resource, data);
					else write_pe_record(resource, data);
				}
				return std::move(output_);
			}

		private:
			void write_byte(std::uint8_t value) { output_.bytes.push_back(value); }
			void write_word(std::uint16_t value)
			{
				write_byte(static_cast<std::uint8_t>(value));
				write_byte(static_cast<std::uint8_t>(value >> 8));
			}
			void write_dword(std::uint32_t value)
			{
				write_word(static_cast<std::uint16_t>(value));
				write_word(static_cast<std::uint16_t>(value >> 16));
			}
			void align(std::size_t boundary)
			{
				while (output_.bytes.size() % boundary != 0) write_byte(0);
			}
			void write_utf16(std::string_view value)
			{
				for (std::size_t index = 0; index < value.size(); ++index)
				{
					const auto first = static_cast<std::uint8_t>(value[index]);
					std::uint32_t codepoint = first;
					std::size_t continuation = 0;
					if ((first & 0xe0U) == 0xc0U) { codepoint = first & 0x1fU; continuation = 1; }
					else if ((first & 0xf0U) == 0xe0U) { codepoint = first & 0x0fU; continuation = 2; }
					else if ((first & 0xf8U) == 0xf0U) { codepoint = first & 0x07U; continuation = 3; }
					for (std::size_t item = 0; item < continuation && index + 1 < value.size(); ++item)
						codepoint = (codepoint << 6) | (static_cast<std::uint8_t>(value[++index]) & 0x3fU);
					if (codepoint <= 0xffffU) write_word(static_cast<std::uint16_t>(codepoint));
					else
					{
						codepoint -= 0x10000U;
						write_word(static_cast<std::uint16_t>(0xd800U + (codepoint >> 10)));
						write_word(static_cast<std::uint16_t>(0xdc00U + (codepoint & 0x3ffU)));
					}
				}
				write_word(0);
			}
			void write_identifier(const ResourceIdentifier& identifier)
			{
				if (const auto* ordinal = std::get_if<std::uint16_t>(&identifier))
				{
					if (target_ == Target::ne) write_byte(0xff);
					else write_word(0xffff);
					write_word(*ordinal);
				}
				else if (target_ == Target::ne)
				{
					const std::string& value = std::get<std::string>(identifier);
					for (unsigned char character : value) write_byte(character);
					write_byte(0);
				}
				else write_utf16(std::get<std::string>(identifier));
			}
			std::uint16_t read_word(const std::vector<std::uint8_t>& bytes, std::size_t offset) const
			{
				return static_cast<std::uint16_t>(bytes[offset] | (static_cast<std::uint16_t>(bytes[offset + 1]) << 8));
			}
			std::uint32_t read_dword(const std::vector<std::uint8_t>& bytes, std::size_t offset) const
			{
				return static_cast<std::uint32_t>(bytes[offset]) |
					(static_cast<std::uint32_t>(bytes[offset + 1]) << 8) |
					(static_cast<std::uint32_t>(bytes[offset + 2]) << 16) |
					(static_cast<std::uint32_t>(bytes[offset + 3]) << 24);
			}
			std::optional<std::vector<std::uint8_t>> read_file(const FileResource& file, const SourceLocation& location)
			{
				std::filesystem::path path = file.path;
				if (path.is_relative()) path = input_path_.parent_path() / path;
				std::ifstream stream(path, std::ios::binary);
				if (!stream)
				{
					output_.diagnostics.push_back({ location, "cannot open resource file: " + path.string() });
					return std::nullopt;
				}
				return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
			}
			bool write_icon_cursor(const ResourceDefinition& resource, const FileResource& file, bool icon)
			{
				const auto bytes = read_file(file, resource.location);
				if (!bytes) return false;
				if (bytes->size() < 6 || read_word(*bytes, 0) != 0 || read_word(*bytes, 2) != (icon ? 1 : 2))
				{
					output_.diagnostics.push_back({ resource.location, icon ? "invalid ICO header" : "invalid CUR header" });
					return false;
				}
				const std::uint16_t count = read_word(*bytes, 4);
				if (count == 0 || count > (bytes->size() - 6) / 16)
				{
					output_.diagnostics.push_back({ resource.location, "invalid icon/cursor directory entry count" });
					return false;
				}
				struct Image
				{
					std::uint16_t id;
					std::uint8_t width;
					std::uint8_t height;
					std::uint8_t color_count;
					std::uint16_t field1;
					std::uint16_t field2;
					std::vector<std::uint8_t> data;
				};
				std::vector<Image> images;
				std::vector<std::uint8_t> group;
				append_word(group, 0);
				append_word(group, icon ? 1 : 2);
				append_word(group, count);
				std::uint16_t next_id = 1;
				auto& used_ids = icon ? used_icon_ids_ : used_cursor_ids_;
				const auto id_in_use = [&](std::uint16_t candidate)
				{
					return std::find(used_ids.begin(), used_ids.end(), candidate) != used_ids.end() ||
						std::any_of(images.begin(), images.end(), [candidate](const Image& image) { return image.id == candidate; });
				};
				for (std::uint16_t index = 0; index < count; ++index)
				{
					const std::size_t entry = 6 + static_cast<std::size_t>(index) * 16;
					const std::uint32_t image_size = read_dword(*bytes, entry + 8);
					const std::uint32_t image_offset = read_dword(*bytes, entry + 12);
					if (image_size == 0 || image_offset < 6U + static_cast<std::uint32_t>(count) * 16U ||
						image_offset > bytes->size() || image_size > bytes->size() - image_offset)
					{
						output_.diagnostics.push_back({ resource.location, "icon/cursor image data is outside the container bounds" });
						return false;
					}
					while (next_id != 0 && id_in_use(next_id)) ++next_id;
					if (next_id == 0)
					{
						output_.diagnostics.push_back({ resource.location, "no available numeric resource IDs for icon/cursor images" });
						return false;
					}
					Image image{ next_id++, (*bytes)[entry], (*bytes)[entry + 1], (*bytes)[entry + 2],
						read_word(*bytes, entry + 4), read_word(*bytes, entry + 6), {} };
					if (!icon)
					{
						append_word(image.data, image.field1);
						append_word(image.data, image.field2);
					}
					image.data.insert(image.data.end(), bytes->begin() + image_offset, bytes->begin() + image_offset + image_size);
					group.push_back(image.width);
					group.push_back(image.height);
					const bool ne_dib_cursor = target_ == Target::ne && !icon && image.data.size() >= 24 &&
						read_dword(image.data, 4) >= 20;
					group.push_back(ne_dib_cursor ? static_cast<std::uint8_t>(image.field1) : image.color_count);
					group.push_back(0);
					append_word(group, ne_dib_cursor ? read_word(image.data, 16) : image.field1);
					append_word(group, ne_dib_cursor ? read_word(image.data, 18) : image.field2);
					const std::size_t group_image_size = target_ == Target::ne ? image.data.size() :
						image.data.size() - (icon ? 0 : 4);
					append_dword(group, static_cast<std::uint32_t>(group_image_size));
					append_word(group, image.id);
					images.push_back(std::move(image));
				}
				if (target_ == Target::ne)
				{
					for (const Image& image : images)
					{
						ResourceDefinition image_resource = resource;
						image_resource.name = image.id;
						image_resource.metadata.memory_flags = 0x1010;
						write_ne_record(image_resource, image.data);
						used_ids.push_back(image.id);
					}
				}
				ResourceDefinition group_resource = resource;
				group_resource.type = static_cast<std::uint16_t>(icon ? 14 : 12);
				if (target_ == Target::ne)
				{
					group_resource.metadata.memory_flags = 0x1030;
					write_ne_record(group_resource, group);
				}
				else
				{
					for (const Image& image : images)
					{
						ResourceDefinition image_resource = resource;
						image_resource.type = static_cast<std::uint16_t>(icon ? 3 : 1);
						image_resource.name = image.id;
						write_pe_record(image_resource, image.data);
						used_ids.push_back(image.id);
					}
					write_pe_record(group_resource, group);
				}
				return true;
			}
			bool make_payload(const ResourceDefinition& resource, std::vector<std::uint8_t>& data)
			{
				if (const auto* menu = std::get_if<MenuResource>(&resource.payload))
				{
					append_word(data, menu->extended ? 1 : 0);
					append_word(data, 0);
					append_menu_items(data, menu->items);
					return true;
				}
				if (const auto* dialog = std::get_if<DialogResource>(&resource.payload))
				{
					if (target_ == Target::ne && dialog->controls.size() > 0xff)
					{
						output_.diagnostics.push_back({ resource.location, "Win16 dialogs cannot contain more than 255 controls" });
						return false;
					}
					for (const DialogControl& control : dialog->controls)
					{
						std::size_t creation_data_size = 0;
						const std::size_t creation_data_limit = target_ == Target::ne ? 0xffU : 0xffffU;
						for (const RawDataElement& element : control.creation_data)
						{
							const auto* text = std::get_if<std::string>(&element.value);
							if (text == nullptr)
						{
								if (creation_data_limit - creation_data_size < 2)
								{
									output_.diagnostics.push_back({ resource.location, target_ == Target::ne ?
										"Win16 dialog control creation data cannot exceed 255 bytes" :
										"dialog control creation data cannot exceed 65535 bytes" });
									return false;
								}
								creation_data_size += 2;
						}
							else
						{
								const std::size_t remaining = creation_data_limit - creation_data_size;
								if (text->size() >= remaining)
								{
									output_.diagnostics.push_back({ resource.location, target_ == Target::ne ?
										"Win16 dialog control creation data cannot exceed 255 bytes" :
										"dialog control creation data cannot exceed 65535 bytes" });
									return false;
								}
								creation_data_size += text->size() + 1;
						}
					}
					}
					append_dialog(data, *dialog);
					return true;
				}
				if (const auto* version = std::get_if<VersionInfoResource>(&resource.payload))
				{
					if (target_ == Target::ne)
					{
						output_.diagnostics.push_back({ resource.location, "VERSIONINFO is not supported for NE resources" });
						return false;
					}
					data = make_version_info(*version);
					return true;
				}
				if (const auto* accelerators = std::get_if<AcceleratorTable>(&resource.payload))
				{
					for (std::size_t index = 0; index < accelerators->entries.size(); ++index)
					{
						const AcceleratorEntry& entry = accelerators->entries[index];
						std::uint16_t flags = entry.flags;
						if (index + 1 == accelerators->entries.size()) flags |= 0x0080;
						data.push_back(static_cast<std::uint8_t>(flags));
						if (target_ != Target::ne) data.push_back(0);
						std::uint16_t key = 0;
						if (const auto* ordinal = std::get_if<std::uint16_t>(&entry.key)) key = *ordinal;
						else
						{
							const std::string& text = std::get<std::string>(entry.key);
						if (!text.empty()) key = static_cast<std::uint8_t>(text.front());
						}
						append_word(data, key);
						append_word(data, entry.command_id);
					}
					return true;
				}
				if (const auto* raw = std::get_if<RawResource>(&resource.payload))
				{
					for (const RawDataElement& element : raw->elements)
					{
						if (const auto* number = std::get_if<std::int64_t>(&element.value))
						{
							const std::uint64_t value = static_cast<std::uint64_t>(*number);
						if (element.width == RawElementWidth::dword)
						{
							for (unsigned shift = 0; shift < 32; shift += 8) data.push_back(static_cast<std::uint8_t>(value >> shift));
						}
						else
						{
							data.push_back(static_cast<std::uint8_t>(value));
							data.push_back(static_cast<std::uint8_t>(value >> 8));
						}
						}
						else
						{
							const std::string& text = std::get<std::string>(element.value);
						if (element.wide_string && target_ != Target::ne)
						{
							for (unsigned char character : text) { data.push_back(character); data.push_back(0); }
						}
						else
					{
						data.insert(data.end(), text.begin(), text.end());
						}
						}
					}
					return true;
				}
				if (const auto* file = std::get_if<FileResource>(&resource.payload))
				{
					auto contents = read_file(*file, resource.location);
					if (!contents) return false;
					data = std::move(*contents);
					return true;
				}
				output_.diagnostics.push_back({ resource.location, "resource payload is not supported by this writer yet" });
				return false;
			}
			void append_word(std::vector<std::uint8_t>& data, std::uint16_t value)
			{
				data.push_back(static_cast<std::uint8_t>(value));
				data.push_back(static_cast<std::uint8_t>(value >> 8));
			}
			void append_menu_text(std::vector<std::uint8_t>& data, std::string_view text)
			{
				if (target_ == Target::ne)
				{
					data.insert(data.end(), text.begin(), text.end());
					data.push_back(0);
					return;
				}
				for (unsigned char character : text) append_word(data, character);
				append_word(data, 0);
			}
			void append_dword(std::vector<std::uint8_t>& data, std::uint32_t value)
			{
				append_word(data, static_cast<std::uint16_t>(value));
				append_word(data, static_cast<std::uint16_t>(value >> 16));
			}
			void append_identifier(std::vector<std::uint8_t>& data, const ResourceIdentifier& identifier)
			{
				if (const auto* ordinal = std::get_if<std::uint16_t>(&identifier))
				{
					append_word(data, 0xffff);
					append_word(data, *ordinal);
				}
				else append_utf16(data, std::get<std::string>(identifier));
			}
			void append_utf16(std::vector<std::uint8_t>& data, std::string_view value)
			{
				std::vector<std::uint8_t> encoded;
				for (std::size_t index = 0; index < value.size(); ++index)
				{
					const auto first = static_cast<std::uint8_t>(value[index]);
					std::uint32_t codepoint = first;
					std::size_t continuation = 0;
					if ((first & 0xe0U) == 0xc0U) { codepoint = first & 0x1fU; continuation = 1; }
					else if ((first & 0xf0U) == 0xe0U) { codepoint = first & 0x0fU; continuation = 2; }
					else if ((first & 0xf8U) == 0xf0U) { codepoint = first & 0x07U; continuation = 3; }
					for (std::size_t item = 0; item < continuation && index + 1 < value.size(); ++item)
						codepoint = (codepoint << 6) | (static_cast<std::uint8_t>(value[++index]) & 0x3fU);
					if (codepoint <= 0xffffU) append_word(encoded, static_cast<std::uint16_t>(codepoint));
					else
					{
						codepoint -= 0x10000U;
						append_word(encoded, static_cast<std::uint16_t>(0xd800U + (codepoint >> 10)));
						append_word(encoded, static_cast<std::uint16_t>(0xdc00U + (codepoint & 0x3ffU)));
					}
				}
				encoded.push_back(0);
				encoded.push_back(0);
				data.insert(data.end(), encoded.begin(), encoded.end());
			}
			void append_dialog(std::vector<std::uint8_t>& data, const DialogResource& dialog)
			{
				if (target_ == Target::ne)
				{
					append_dword(data, dialog.style);
					data.push_back(static_cast<std::uint8_t>(dialog.controls.size()));
					append_word(data, static_cast<std::uint16_t>(dialog.x));
					append_word(data, static_cast<std::uint16_t>(dialog.y));
					append_word(data, static_cast<std::uint16_t>(dialog.width));
					append_word(data, static_cast<std::uint16_t>(dialog.height));
					if (dialog.menu) append_ne_dialog_identifier(data, *dialog.menu); else data.push_back(0);
					if (dialog.window_class) append_ne_dialog_identifier(data, *dialog.window_class); else data.push_back(0);
					append_menu_text(data, dialog.caption);
					if (dialog.font)
					{
						append_word(data, dialog.font->point_size);
						data.insert(data.end(), dialog.font->face.begin(), dialog.font->face.end());
						data.push_back(0);
					}
					for (const DialogControl& control : dialog.controls)
					{
						append_word(data, static_cast<std::uint16_t>(control.x));
						append_word(data, static_cast<std::uint16_t>(control.y));
						append_word(data, static_cast<std::uint16_t>(control.width));
						append_word(data, static_cast<std::uint16_t>(control.height));
						append_word(data, static_cast<std::uint16_t>(control.id));
						append_dword(data, control.style);
						append_ne_dialog_class(data, control.class_name);
						append_menu_text(data, control.text);
						std::vector<std::uint8_t> creation_data;
						for (const RawDataElement& element : control.creation_data)
						{
							if (const auto* number = std::get_if<std::int64_t>(&element.value))
								append_word(creation_data, static_cast<std::uint16_t>(*number));
							else
							{
								const std::string& value = std::get<std::string>(element.value);
								creation_data.insert(creation_data.end(), value.begin(), value.end());
								creation_data.push_back(0);
							}
						}
						data.push_back(static_cast<std::uint8_t>(creation_data.size()));
						data.insert(data.end(), creation_data.begin(), creation_data.end());
					}
					return;
				}
				if (dialog.extended)
				{
					append_word(data, 1);
					append_word(data, 0xffff);
					append_dword(data, dialog.help_id);
					append_dword(data, dialog.extended_style);
					append_dword(data, dialog.style);
				}
				else
				{
					append_dword(data, dialog.style);
					append_dword(data, dialog.extended_style);
				}
				append_word(data, static_cast<std::uint16_t>(dialog.controls.size()));
				append_word(data, static_cast<std::uint16_t>(dialog.x));
				append_word(data, static_cast<std::uint16_t>(dialog.y));
				append_word(data, static_cast<std::uint16_t>(dialog.width));
				append_word(data, static_cast<std::uint16_t>(dialog.height));
				if (dialog.menu) append_identifier(data, *dialog.menu); else append_word(data, 0);
				if (dialog.window_class) append_identifier(data, *dialog.window_class); else append_word(data, 0);
				append_utf16(data, dialog.caption);
				if (dialog.font)
				{
					if (dialog.extended)
					{
						append_word(data, dialog.font->weight.value_or(0));
						data.push_back(dialog.font->italic.value_or(0));
						data.push_back(dialog.font->character_set.value_or(1));
					}
					append_word(data, dialog.font->point_size);
					append_utf16(data, dialog.font->face);
				}
				for (const DialogControl& control : dialog.controls)
				{
					while (data.size() % 4 != 0) data.push_back(0);
					if (dialog.extended)
					{
						append_dword(data, 0);
						append_dword(data, control.extended_style);
						append_dword(data, control.style);
					}
					else
					{
						append_dword(data, control.style);
						append_dword(data, control.extended_style);
					}
					append_word(data, static_cast<std::uint16_t>(control.x));
					append_word(data, static_cast<std::uint16_t>(control.y));
					append_word(data, static_cast<std::uint16_t>(control.width));
					append_word(data, static_cast<std::uint16_t>(control.height));
					if (dialog.extended) append_dword(data, control.id);
					else append_word(data, static_cast<std::uint16_t>(control.id));
					append_dialog_class(data, control.class_name);
					append_utf16(data, control.text);
					const std::size_t extra_offset = data.size();
					append_word(data, 0);
					if (!control.creation_data.empty())
					{
						std::size_t extra_size = 0;
						for (const RawDataElement& element : control.creation_data)
						{
							if (const auto* text = std::get_if<std::string>(&element.value)) extra_size += text->size() + 1;
							else extra_size += 2;
						}
						data[extra_offset] = static_cast<std::uint8_t>(extra_size);
						data[extra_offset + 1] = static_cast<std::uint8_t>(extra_size >> 8);
						for (const RawDataElement& element : control.creation_data)
						{
							if (const auto* number = std::get_if<std::int64_t>(&element.value))
							{
								append_word(data, static_cast<std::uint16_t>(*number));
							}
							else
							{
								const std::string& value = std::get<std::string>(element.value);
								data.insert(data.end(), value.begin(), value.end());
								data.push_back(0);
							}
						}
					}
				}
			}
			void pad_to_dword(std::vector<std::uint8_t>& data)
			{
				while (data.size() % 4 != 0) data.push_back(0);
			}
			std::vector<std::uint8_t> encode_utf16(std::string_view value)
			{
				std::vector<std::uint8_t> encoded;
				append_utf16(encoded, value);
				return encoded;
			}
			std::vector<std::uint8_t> make_version_node(const VersionNode& node)
			{
				std::vector<std::uint8_t> block(6, 0);
				const std::vector<std::uint8_t> key = encode_utf16(node.key);
				block.insert(block.end(), key.begin(), key.end());
				pad_to_dword(block);
				std::vector<std::uint8_t> value;
				std::uint16_t value_length = 0;
				std::uint16_t type = 0;
				if (node.text_value)
				{
					value = encode_utf16(node.string_value);
					value_length = static_cast<std::uint16_t>(value.size() / 2);
					type = 1;
				}
				else
				{
					for (std::uint32_t item : node.numeric_values)
					{
						append_word(value, static_cast<std::uint16_t>(item));
					}
					value_length = static_cast<std::uint16_t>(value.size());
				}
				block.insert(block.end(), value.begin(), value.end());
				if (!node.children.empty()) pad_to_dword(block);
				for (const VersionNode& child : node.children)
				{
					const std::vector<std::uint8_t> encoded_child = make_version_node(child);
					block.insert(block.end(), encoded_child.begin(), encoded_child.end());
				}
				if (block.size() > 0xffff) return {};
				block[0] = static_cast<std::uint8_t>(block.size());
				block[1] = static_cast<std::uint8_t>(block.size() >> 8);
				block[2] = static_cast<std::uint8_t>(value_length);
				block[3] = static_cast<std::uint8_t>(value_length >> 8);
				block[4] = static_cast<std::uint8_t>(type);
				block[5] = static_cast<std::uint8_t>(type >> 8);
				return block;
			}
			std::vector<std::uint8_t> make_version_info(const VersionInfoResource& info)
			{
				std::vector<std::uint8_t> block(6, 0);
				const std::vector<std::uint8_t> key = encode_utf16("VS_VERSION_INFO");
				block.insert(block.end(), key.begin(), key.end());
				pad_to_dword(block);
				for (std::uint32_t field : info.fixed_file_info) append_dword(block, field);
				pad_to_dword(block);
				for (const VersionNode& child : info.children)
				{
					const std::vector<std::uint8_t> encoded_child = make_version_node(child);
					if (encoded_child.empty()) return {};
					block.insert(block.end(), encoded_child.begin(), encoded_child.end());
				}
				if (block.size() > 0xffff) return {};
				block[0] = static_cast<std::uint8_t>(block.size());
				block[1] = static_cast<std::uint8_t>(block.size() >> 8);
				block[2] = 52;
				block[3] = 0;
				return block;
			}
			void append_dialog_class(std::vector<std::uint8_t>& data, std::string_view class_name)
			{
				static const std::unordered_map<std::string, std::uint16_t> ordinals{
					{ "BUTTON", std::uint16_t{ 0x80 } }, { "EDIT", std::uint16_t{ 0x81 } },
					{ "STATIC", std::uint16_t{ 0x82 } }, { "LISTBOX", std::uint16_t{ 0x83 } },
					{ "SCROLLBAR", std::uint16_t{ 0x84 } }, { "COMBOBOX", std::uint16_t{ 0x85 } }
				};
				const auto found = ordinals.find(std::string(class_name));
				if (found == ordinals.end()) append_utf16(data, class_name);
				else
				{
					append_word(data, 0xffff);
					append_word(data, found->second);
				}
			}
			void append_ne_dialog_identifier(std::vector<std::uint8_t>& data, const ResourceIdentifier& identifier)
			{
				if (const auto* ordinal = std::get_if<std::uint16_t>(&identifier))
				{
					data.push_back(0xff);
					append_word(data, *ordinal);
				}
				else
				{
					const std::string& value = std::get<std::string>(identifier);
					data.insert(data.end(), value.begin(), value.end());
					data.push_back(0);
				}
			}
			void append_ne_dialog_class(std::vector<std::uint8_t>& data, std::string_view class_name)
			{
				static const std::unordered_map<std::string, std::uint8_t> ordinals{
					{ "BUTTON", std::uint8_t{ 0x80 } }, { "EDIT", std::uint8_t{ 0x81 } },
					{ "STATIC", std::uint8_t{ 0x82 } }, { "LISTBOX", std::uint8_t{ 0x83 } },
					{ "SCROLLBAR", std::uint8_t{ 0x84 } }, { "COMBOBOX", std::uint8_t{ 0x85 } }
				};
				const auto found = ordinals.find(std::string(class_name));
				if (found != ordinals.end()) data.push_back(found->second);
				else
				{
					data.insert(data.end(), class_name.begin(), class_name.end());
					data.push_back(0);
				}
			}
			void append_string_table_text(std::vector<std::uint8_t>& data, std::string_view text)
			{
				std::vector<std::uint8_t> encoded;
				if (target_ == Target::ne)
				{
					encoded.assign(text.begin(), text.end());
				}
				else
				{
					for (unsigned char character : text) append_word(encoded, character);
				}
				if (target_ == Target::ne) data.push_back(static_cast<std::uint8_t>(encoded.size()));
				else append_word(data, static_cast<std::uint16_t>(encoded.size() / 2));
				data.insert(data.end(), encoded.begin(), encoded.end());
			}
			void write_string_table(const ResourceDefinition& resource, const StringTableResource& strings)
			{
				if (target_ == Target::ne && std::any_of(strings.entries.begin(), strings.entries.end(),
					[](const StringTableEntry& entry) { return entry.text.size() > 0xff; }))
				{
					output_.diagnostics.push_back({ resource.location, "Win16 string table entries cannot exceed 255 bytes" });
					return;
				}
				std::map<std::uint16_t, std::array<const std::string*, 16>> blocks;
				for (const StringTableEntry& entry : strings.entries)
				{
					const std::uint16_t block = static_cast<std::uint16_t>((entry.id >> 4) + 1);
					blocks[block][entry.id & 0x0f] = &entry.text;
				}
				for (const auto& [block, entries] : blocks)
				{
					std::vector<std::uint8_t> data;
					for (const std::string* text : entries)
					{
						if (text == nullptr)
						{
							if (target_ == Target::ne) data.push_back(0);
							else append_word(data, 0);
						}
						else append_string_table_text(data, *text);
					}
					ResourceDefinition block_resource = resource;
					block_resource.type = std::uint16_t{ 6 };
					block_resource.name = block;
					if (target_ == Target::ne) write_ne_record(block_resource, data);
					else write_pe_record(block_resource, data);
				}
			}
			void append_menu_items(std::vector<std::uint8_t>& data, const std::vector<MenuItem>& items)
			{
				for (std::size_t index = 0; index < items.size(); ++index)
				{
					const MenuItem& item = items[index];
					std::uint16_t flags = static_cast<std::uint16_t>(item.flags);
					if (item.kind == MenuItemKind::popup) flags |= 0x0010;
					if (index + 1 == items.size()) flags |= 0x0080;
					append_word(data, flags);
					if (item.kind != MenuItemKind::popup) append_word(data, static_cast<std::uint16_t>(item.command_id));
					if (item.kind != MenuItemKind::separator) append_menu_text(data, item.text);
					if (item.kind == MenuItemKind::popup) append_menu_items(data, item.children);
				}
			}
			void write_ne_record(const ResourceDefinition& resource, const std::vector<std::uint8_t>& data)
				{
					write_identifier(resource.type);
					write_identifier(resource.name);
					write_word(resource.metadata.memory_flags);
					write_dword(static_cast<std::uint32_t>(data.size()));
					output_.bytes.insert(output_.bytes.end(), data.begin(), data.end());
				}
			void write_pe_record(const ResourceDefinition& resource, const std::vector<std::uint8_t>& data)
			{
				align(4);
				const std::size_t record_start = output_.bytes.size();
				write_dword(0);
				write_dword(0);
				write_identifier(resource.type);
				write_identifier(resource.name);
				align(4);
				write_dword(resource.metadata.data_version);
				write_word(resource.metadata.memory_flags);
				write_word(resource.metadata.language_id);
				write_dword(resource.metadata.version);
				write_dword(resource.metadata.characteristics);
				const std::size_t header_size = output_.bytes.size() - record_start;
				for (unsigned shift = 0; shift < 32; shift += 8)
				{
					output_.bytes[record_start + shift / 8] = static_cast<std::uint8_t>(data.size() >> shift);
					output_.bytes[record_start + 4 + shift / 8] = static_cast<std::uint8_t>(header_size >> shift);
				}
				output_.bytes.insert(output_.bytes.end(), data.begin(), data.end());
				align(4);
			}

			Target target_;
			std::filesystem::path input_path_;
			std::vector<std::uint16_t> used_icon_ids_;
			std::vector<std::uint16_t> used_cursor_ids_;
			ResourceWriteOutput output_;
		};
	}

	ResourceWriteOutput write_resource_file(
		const ResourceDocument& document,
		Target target,
		const std::filesystem::path& input_path)
	{
		Writer writer(target, input_path);
		return writer.run(document);
	}
}
