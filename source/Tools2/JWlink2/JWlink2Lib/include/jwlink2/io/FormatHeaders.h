#pragma once

#include <cstddef>
#include <cstdint>

namespace jwlink2::io
{
#pragma pack(push, 1)
	struct DosMzHeader
	{
		std::uint16_t magic;
		std::uint16_t bytes_in_last_page;
		std::uint16_t pages_in_file;
		std::uint16_t relocation_count;
		std::uint16_t header_paragraphs;
		std::uint16_t minimum_extra_paragraphs;
		std::uint16_t maximum_extra_paragraphs;
		std::uint16_t initial_ss;
		std::uint16_t initial_sp;
		std::uint16_t checksum;
		std::uint16_t initial_ip;
		std::uint16_t initial_cs;
		std::uint16_t relocation_table_offset;
		std::uint16_t overlay_number;
		std::uint16_t reserved[4];
		std::uint16_t oem_id;
		std::uint16_t oem_info;
		std::uint16_t reserved2[10];
		std::uint32_t new_header_offset;
	};
	static_assert(sizeof(DosMzHeader) == 64);

	struct CoffFileHeader
	{
		std::uint16_t machine;
		std::uint16_t section_count;
		std::uint32_t timestamp;
		std::uint32_t symbol_table_offset;
		std::uint32_t symbol_count;
		std::uint16_t optional_header_size;
		std::uint16_t characteristics;
	};
	static_assert(sizeof(CoffFileHeader) == 20);

	struct CoffSectionHeader
	{
		std::uint8_t name[8];
		std::uint32_t virtual_size_or_physical_address;
		std::uint32_t virtual_address;
		std::uint32_t raw_data_size;
		std::uint32_t raw_data_offset;
		std::uint32_t relocation_offset;
		std::uint32_t line_number_offset;
		std::uint16_t relocation_count;
		std::uint16_t line_number_count;
		std::uint32_t characteristics;
	};
	static_assert(sizeof(CoffSectionHeader) == 40);

	struct CoffRelocationHeader
	{
		std::uint32_t virtual_address;
		std::uint32_t symbol_table_index;
		std::uint16_t type;
	};
	static_assert(sizeof(CoffRelocationHeader) == 10);

	struct CoffSymbolName
	{
		union
		{
			std::uint8_t short_name[8];
			struct
			{
				std::uint32_t zeroes;
				std::uint32_t string_table_offset;
			} long_name;
		} value;
	};
	static_assert(sizeof(CoffSymbolName) == 8);

	struct CoffSymbolHeader
	{
		CoffSymbolName name;
		std::uint32_t value;
		std::int16_t section_number;
		std::uint16_t type;
		std::uint8_t storage_class;
		std::uint8_t auxiliary_count;
	};
	static_assert(sizeof(CoffSymbolHeader) == 18);

	struct CoffArchiveMemberHeader
	{
		std::uint8_t name[16];
		std::uint8_t date[12];
		std::uint8_t user_id[6];
		std::uint8_t group_id[6];
		std::uint8_t mode[8];
		std::uint8_t size[10];
		std::uint8_t trailer[2];
	};
	static_assert(sizeof(CoffArchiveMemberHeader) == 60);

	struct CoffImportObjectHeader
	{
		std::uint16_t signature1;
		std::uint16_t signature2;
		std::uint16_t version;
		std::uint16_t machine;
		std::uint32_t timestamp;
		std::uint32_t data_size;
		std::uint16_t ordinal_or_hint;
		std::uint16_t type_and_name_type;
	};
	static_assert(sizeof(CoffImportObjectHeader) == 20);

	struct OmfRecordHeader
	{
		std::uint8_t type;
		std::uint16_t length;
	};
	static_assert(sizeof(OmfRecordHeader) == 3);

	struct PeDosStub
	{
		DosMzHeader header;
		std::uint8_t stub[64];
	};
	static_assert(sizeof(PeDosStub) == 0x80);

	struct PeSignature
	{
		std::uint32_t value;
	};
	static_assert(sizeof(PeSignature) == 4);

	struct PeDataDirectory
	{
		std::uint32_t virtual_address;
		std::uint32_t size;
	};
	static_assert(sizeof(PeDataDirectory) == 8);

	struct Pe32OptionalHeader
	{
		std::uint16_t magic;
		std::uint8_t major_linker_version;
		std::uint8_t minor_linker_version;
		std::uint32_t size_of_code;
		std::uint32_t size_of_initialized_data;
		std::uint32_t size_of_uninitialized_data;
		std::uint32_t address_of_entry_point;
		std::uint32_t base_of_code;
		std::uint32_t base_of_data;
		std::uint32_t image_base;
		std::uint32_t section_alignment;
		std::uint32_t file_alignment;
		std::uint16_t major_operating_system_version;
		std::uint16_t minor_operating_system_version;
		std::uint16_t major_image_version;
		std::uint16_t minor_image_version;
		std::uint16_t major_subsystem_version;
		std::uint16_t minor_subsystem_version;
		std::uint32_t win32_version_value;
		std::uint32_t size_of_image;
		std::uint32_t size_of_headers;
		std::uint32_t checksum;
		std::uint16_t subsystem;
		std::uint16_t dll_characteristics;
		std::uint32_t size_of_stack_reserve;
		std::uint32_t size_of_stack_commit;
		std::uint32_t size_of_heap_reserve;
		std::uint32_t size_of_heap_commit;
		std::uint32_t loader_flags;
		std::uint32_t number_of_rva_and_sizes;
		PeDataDirectory data_directories[16];
	};
	static_assert(sizeof(Pe32OptionalHeader) == 224);
	static_assert(offsetof(Pe32OptionalHeader, image_base) == 28);
	static_assert(offsetof(Pe32OptionalHeader, data_directories) == 96);

	struct Pe32PlusOptionalHeader
	{
		std::uint16_t magic;
		std::uint8_t major_linker_version;
		std::uint8_t minor_linker_version;
		std::uint32_t size_of_code;
		std::uint32_t size_of_initialized_data;
		std::uint32_t size_of_uninitialized_data;
		std::uint32_t address_of_entry_point;
		std::uint32_t base_of_code;
		std::uint64_t image_base;
		std::uint32_t section_alignment;
		std::uint32_t file_alignment;
		std::uint16_t major_operating_system_version;
		std::uint16_t minor_operating_system_version;
		std::uint16_t major_image_version;
		std::uint16_t minor_image_version;
		std::uint16_t major_subsystem_version;
		std::uint16_t minor_subsystem_version;
		std::uint32_t win32_version_value;
		std::uint32_t size_of_image;
		std::uint32_t size_of_headers;
		std::uint32_t checksum;
		std::uint16_t subsystem;
		std::uint16_t dll_characteristics;
		std::uint64_t size_of_stack_reserve;
		std::uint64_t size_of_stack_commit;
		std::uint64_t size_of_heap_reserve;
		std::uint64_t size_of_heap_commit;
		std::uint32_t loader_flags;
		std::uint32_t number_of_rva_and_sizes;
		PeDataDirectory data_directories[16];
	};
	static_assert(sizeof(Pe32PlusOptionalHeader) == 240);
	static_assert(offsetof(Pe32PlusOptionalHeader, image_base) == 24);
	static_assert(offsetof(Pe32PlusOptionalHeader, data_directories) == 112);

	struct PeSectionHeader
	{
		std::uint8_t name[8];
		std::uint32_t virtual_size;
		std::uint32_t virtual_address;
		std::uint32_t size_of_raw_data;
		std::uint32_t pointer_to_raw_data;
		std::uint32_t pointer_to_relocations;
		std::uint32_t pointer_to_line_numbers;
		std::uint16_t number_of_relocations;
		std::uint16_t number_of_line_numbers;
		std::uint32_t characteristics;
	};
	static_assert(sizeof(PeSectionHeader) == 40);
#pragma pack(pop)
}
