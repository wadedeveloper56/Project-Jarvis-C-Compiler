#pragma once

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
#pragma pack(pop)
}
