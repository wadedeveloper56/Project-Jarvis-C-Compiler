#include "pch.h"
#include "ObjectBuilders.h"

#include <jwlink2/io/ByteStream.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace jwlink2::tests
{
	namespace
	{
		void write_text(io::ByteWriter& writer, std::string_view text)
		{
			writer.write_bytes(std::as_bytes(std::span(text.data(), text.size())));
		}

		void write_padded(io::ByteWriter& writer, std::string_view text, std::size_t width, char fill = '\0')
		{
			write_text(writer, text);
			for (std::size_t i = text.size(); i < width; ++i) writer.write_u8(static_cast<std::uint8_t>(fill));
		}

		void append_omf_record(io::ByteWriter& file, std::uint8_t type, std::span<const std::byte> payload, bool corrupt = false)
		{
			const auto length = static_cast<std::uint16_t>(payload.size() + 1);
			file.write_u8(type);
			file.write_u16_le(length);
			file.write_bytes(payload);
			std::uint32_t sum = type + static_cast<std::uint8_t>(length & 0xFFU) + static_cast<std::uint8_t>(length >> 8);
			for (const auto value : payload) sum += std::to_integer<std::uint8_t>(value);
			file.write_u8(static_cast<std::uint8_t>(0U - sum + (corrupt ? 1U : 0U)));
		}

		void write_omf_name(io::ByteWriter& writer, std::string_view name)
		{
			writer.write_u8(static_cast<std::uint8_t>(name.size()));
			write_text(writer, name);
		}

		void append_archive_member(io::ByteWriter& archive, std::string_view name, std::span<const std::byte> data)
		{
			write_padded(archive, name, 16, ' ');
			write_padded(archive, "0", 12, ' ');
			write_padded(archive, "0", 6, ' ');
			write_padded(archive, "0", 6, ' ');
			write_padded(archive, "0", 8, ' ');
			write_padded(archive, std::to_string(data.size()), 10, ' ');
			write_text(archive, "`\n");
			archive.write_bytes(data);
			if ((data.size() & 1U) != 0) archive.write_u8('\n');
		}
	}

	std::vector<std::byte> make_coff_object(bool x64, bool include_relocation, bool unsupported_relocation, bool long_names)
	{
		io::ByteWriter writer;
		const std::uint16_t machine = x64 ? 0x8664 : 0x014C;
		const std::uint32_t raw_offset = 60;
		const std::uint32_t relocation_offset = include_relocation ? raw_offset + 4 : 0;
		const std::uint32_t symbol_offset = raw_offset + 4 + (include_relocation ? 10 : 0);
		writer.write_u16_le(machine);
		writer.write_u16_le(1);
		writer.write_u32_le(0);
		writer.write_u32_le(symbol_offset);
		writer.write_u32_le(1);
		writer.write_u16_le(0);
		writer.write_u16_le(0);

		if (long_names) write_padded(writer, "/4", 8);
		else write_padded(writer, ".text", 8);
		writer.write_u32_le(0);
		writer.write_u32_le(0);
		writer.write_u32_le(x64 ? 8 : 4);
		writer.write_u32_le(raw_offset);
		writer.write_u32_le(relocation_offset);
		writer.write_u32_le(0);
		writer.write_u16_le(include_relocation ? 1 : 0);
		writer.write_u16_le(0);
		writer.write_u32_le(0x60000020);
		writer.write_u32_le(0x11223344);

		if (include_relocation)
		{
			writer.write_u32_le(0);
			writer.write_u32_le(0);
			writer.write_u16_le(unsupported_relocation ? 0x7777 : 0x0004);
		}

		if (long_names)
		{
			writer.write_u32_le(0);
			writer.write_u32_le(16);
		}
		else
		{
			write_padded(writer, "entry", 8);
		}
		writer.write_u32_le(0);
		writer.write_u16_le(1);
		writer.write_u16_le(0);
		writer.write_u8(2);
		writer.write_u8(0);

		if (long_names)
		{
			const std::string_view strings{"longsection\0longsymbol\0", 23};
			writer.write_u32_le(static_cast<std::uint32_t>(sizeof(std::uint32_t) + strings.size()));
			write_text(writer, strings);
		}
		else
		{
			writer.write_u32_le(4);
		}
		return std::move(writer).release();
	}

	std::vector<std::byte> make_coff_object_with_import(std::string_view import_name, bool x64)
	{
		io::ByteWriter writer;
		constexpr std::uint32_t raw_offset = 60;
		const std::uint32_t relocation_offset = raw_offset + (x64 ? 8U : 4U);
		const std::uint32_t symbol_offset = relocation_offset + 10;
		writer.write_u16_le(x64 ? 0x8664 : 0x014C);
		writer.write_u16_le(1);
		writer.write_u32_le(0);
		writer.write_u32_le(symbol_offset);
		writer.write_u32_le(2);
		writer.write_u16_le(0);
		writer.write_u16_le(0);

		write_padded(writer, ".text", 8);
		writer.write_u32_le(0);
		writer.write_u32_le(0);
		writer.write_u32_le(x64 ? 8 : 4);
		writer.write_u32_le(raw_offset);
		writer.write_u32_le(relocation_offset);
		writer.write_u32_le(0);
		writer.write_u16_le(1);
		writer.write_u16_le(0);
		writer.write_u32_le(0x60000020);
		writer.write_u32_le(0);
		if (x64) writer.write_u32_le(0);
		writer.write_u32_le(0);
		writer.write_u32_le(1);
		writer.write_u16_le(x64 ? 0x0001 : 0x0006);

		write_padded(writer, "entry", 8);
		writer.write_u32_le(0);
		writer.write_u16_le(1);
		writer.write_u16_le(0);
		writer.write_u8(2);
		writer.write_u8(0);
		writer.write_u32_le(0);
		writer.write_u32_le(4);
		writer.write_u32_le(0);
		writer.write_u16_le(0);
		writer.write_u16_le(0);
		writer.write_u8(2);
		writer.write_u8(0);

		writer.write_u32_le(static_cast<std::uint32_t>(4 + import_name.size() + 1));
		write_text(writer, import_name);
		writer.write_u8(0);
		return std::move(writer).release();
	}

	std::vector<std::byte> make_coff_archive_short_import()
	{
		io::ByteWriter member;
		const std::string_view strings{"CreateFileA\0KERNEL32.dll\0", 25};
		member.write_u16_le(0);
		member.write_u16_le(0xFFFF);
		member.write_u16_le(0);
		member.write_u16_le(0x014C);
		member.write_u32_le(0x12345678);
		member.write_u32_le(static_cast<std::uint32_t>(strings.size()));
		member.write_u16_le(7);
		member.write_u16_le(1U << 2);
		write_text(member, strings);

		io::ByteWriter archive;
		write_text(archive, "!<arch>\n");
		append_archive_member(archive, "import.obj/", member.bytes());
		return std::move(archive).release();
	}

	std::vector<std::byte> make_coff_archive_short_import(
		std::string_view import_name,
		std::string_view dll_name,
		bool x64)
	{
		io::ByteWriter member;
		member.write_u16_le(0);
		member.write_u16_le(0xFFFF);
		member.write_u16_le(0);
		member.write_u16_le(x64 ? 0x8664 : 0x014C);
		member.write_u32_le(0x12345678);
		member.write_u32_le(static_cast<std::uint32_t>(import_name.size() + dll_name.size() + 2));
		member.write_u16_le(0);
		member.write_u16_le(1U << 2);
		write_text(member, import_name);
		member.write_u8(0);
		write_text(member, dll_name);
		member.write_u8(0);

		io::ByteWriter archive;
		write_text(archive, "!<arch>\n");
		append_archive_member(archive, "kernel.obj/", member.bytes());
		return std::move(archive).release();
	}

	std::vector<std::byte> make_coff_archive_long_name()
	{
		io::ByteWriter archive;
		write_text(archive, "!<arch>\n");
		const std::array<std::byte, 8> long_names{
			std::byte{'l'}, std::byte{'i'}, std::byte{'b'}, std::byte{'.'},
			std::byte{'o'}, std::byte{'b'}, std::byte{'j'}, std::byte{'/'} };
		io::ByteWriter table;
		table.write_bytes(long_names);
		table.write_u8('\n');
		append_archive_member(archive, "//", table.bytes());
		const std::array<std::byte, 4> object{std::byte{0}, std::byte{0}, std::byte{0}, std::byte{0}};
		append_archive_member(archive, "/0", object);
		return std::move(archive).release();
	}

	std::vector<std::byte> make_omf_object(bool invalid_checksum, bool use_lidata, bool include_external)
	{
		io::ByteWriter file;
		io::ByteWriter payload;
		write_omf_name(payload, "TESTMOD");
		append_omf_record(file, 0x80, payload.bytes(), invalid_checksum);

		io::ByteWriter names;
		write_omf_name(names, "CODE");
		write_omf_name(names, "CODECLASS");
		write_omf_name(names, "DGROUP");
		append_omf_record(file, 0x96, names.bytes());

		io::ByteWriter segment;
		segment.write_u8(static_cast<std::uint8_t>(3U << 5));
		segment.write_u16_le(4);
		segment.write_u8(1);
		segment.write_u8(2);
		segment.write_u8(0);
		append_omf_record(file, 0x98, segment.bytes());

		io::ByteWriter group;
		group.write_u8(3);
		group.write_u8(0xFF);
		group.write_u8(1);
		append_omf_record(file, 0x9A, group.bytes());

		io::ByteWriter public_symbols;
		public_symbols.write_u8(0);
		public_symbols.write_u8(1);
		write_omf_name(public_symbols, "entry");
		public_symbols.write_u16_le(0);
		public_symbols.write_u8(0);
		append_omf_record(file, 0x90, public_symbols.bytes());

		if (include_external)
		{
			io::ByteWriter external_symbols;
			write_omf_name(external_symbols, "external");
			external_symbols.write_u8(0);
			append_omf_record(file, 0x8C, external_symbols.bytes());
		}

		io::ByteWriter data;
		data.write_u8(1);
		data.write_u16_le(0);
		if (use_lidata)
		{
			data.write_u16_le(1);
			data.write_u16_le(0);
			data.write_u8(3);
			data.write_u8('A');
			data.write_u8('B');
			data.write_u8('C');
			append_omf_record(file, 0xA2, data.bytes());
		}
		else
		{
			data.write_u8(0xAA);
			data.write_u8(0xBB);
			data.write_u8(0xCC);
			data.write_u8(0xDD);
			append_omf_record(file, 0xA0, data.bytes());
		}

		io::ByteWriter fixups;
		append_omf_record(file, 0x9C, fixups.bytes());
		io::ByteWriter modend;
		append_omf_record(file, 0x8A, modend.bytes());
		return std::move(file).release();
	}

	std::vector<std::byte> make_omf_library(bool invalid_dictionary_offset)
	{
		constexpr std::uint16_t page_size = 512;
		io::ByteWriter library;
		io::ByteWriter libhead_payload;
		const std::uint32_t dictionary_offset = invalid_dictionary_offset ? 1023U : 1024U;
		libhead_payload.write_u8(static_cast<std::uint8_t>(dictionary_offset & 0xFFU));
		libhead_payload.write_u8(static_cast<std::uint8_t>((dictionary_offset >> 8) & 0xFFU));
		libhead_payload.write_u8(static_cast<std::uint8_t>((dictionary_offset >> 16) & 0xFFU));
		libhead_payload.write_u16_le(1);
		libhead_payload.write_u8(0);
			static_cast<void>(libhead_payload.write_padding(page_size - 3 - 1 - 6, std::byte{0}));
		append_omf_record(library, 0xF0, libhead_payload.bytes());

		io::ByteWriter module;
		io::ByteWriter theadr;
		write_omf_name(theadr, "LIBMOD");
		append_omf_record(module, 0x80, theadr.bytes());
		io::ByteWriter impdef;
		impdef.write_u8(0);
		impdef.write_u8(0xA0);
		impdef.write_u8(1);
		write_omf_name(impdef, "imported");
		append_omf_record(module, 0x88, impdef.bytes());
		io::ByteWriter modend;
		append_omf_record(module, 0x8A, modend.bytes());

		library.write_bytes(module.bytes());
		const auto padding = page_size - (module.size() % page_size);
			if (padding != page_size) static_cast<void>(library.write_padding(padding));
			static_cast<void>(library.write_padding(page_size));
		return std::move(library).release();
	}
}
