#include "pch.h"
#include "CppUnitTest.h"

#include <Windows.h>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <tuple>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace
{
	using Bytes = std::vector<std::uint8_t>;

	std::string canonical_name(std::string value)
	{
		std::transform(value.begin(), value.end(), value.begin(), [](unsigned char character)
			{ return static_cast<char>(std::toupper(character)); });
		return value;
	}

	struct TemporaryDirectory
	{
		std::filesystem::path path;
		~TemporaryDirectory() { std::error_code error; std::filesystem::remove_all(path, error); }
	};

	std::filesystem::path find_tool(const wchar_t* name, bool x64);
	std::filesystem::path find_omf_reference();
	std::filesystem::path Assembler_path();
	bool run_process(const std::filesystem::path& executable, const std::wstring& arguments,
		const std::filesystem::path& working_directory, std::string* captured_output = nullptr);

	struct Coff
	{
		std::uint16_t machine{};
		std::map<std::string, Bytes> sections;
		std::map<std::string, std::vector<std::tuple<std::uint32_t, std::string, std::uint16_t, std::int64_t>>> relocations;
		std::map<std::string, std::tuple<std::uint32_t, std::int16_t, std::uint8_t>> symbols;
	};

	struct Omf
	{
		std::map<std::string, Bytes> sections;
		std::set<std::string> publics;
		std::map<std::string, std::pair<std::string, std::uint16_t>> public_offsets;
		std::set<std::string> externals;
		std::vector<std::tuple<std::string, std::uint32_t, std::string, std::uint8_t, bool>> fixups;
		std::optional<std::tuple<std::string, std::uint16_t>> start_address;
	};

	Omf read_omf(const std::filesystem::path& path);

	std::uint16_t read_u16(const Bytes& bytes, std::size_t offset)
	{
		if (offset + 2 > bytes.size()) throw std::runtime_error("truncated COFF u16");
		return static_cast<std::uint16_t>(bytes[offset] | (bytes[offset + 1] << 8));
	}

	void verify_rejection_diagnostic(const std::wstring& source, const std::string& expected_diagnostic)
	{
		const auto jwasm = Assembler_path();
		if (jwasm.empty() || !std::filesystem::exists(jwasm))
		{
			Logger::WriteMessage(L"SKIP: Assembler executable unavailable; set Assembler_EXE to its path.");
			return;
		}
		const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
		TemporaryDirectory temporary{ std::filesystem::temp_directory_path() / (L"Assembler-diagnostic-" + std::to_wstring(stamp)) };
		std::filesystem::create_directories(temporary.path);
		const auto input = temporary.path / L"unsupported.asm";
		const auto output = temporary.path / L"unsupported.obj";
		{
			std::wofstream file(input);
			file << source;
		}
		std::string diagnostic;
		const auto arguments = std::wstring(L"-64 -f obj \"") + input.wstring() + L"\" -o \"" + output.wstring() + L"\"";
		Assert::IsFalse(run_process(jwasm, arguments, temporary.path, &diagnostic), L"unsupported source unexpectedly assembled");
		Assert::IsTrue(diagnostic.find(expected_diagnostic) != std::string::npos, L"unsupported source diagnostic changed");
	}

	std::uint32_t read_u32(const Bytes& bytes, std::size_t offset)
	{
		if (offset + 4 > bytes.size()) throw std::runtime_error("truncated COFF u32");
		return static_cast<std::uint32_t>(bytes[offset]) |
			(static_cast<std::uint32_t>(bytes[offset + 1]) << 8) |
			(static_cast<std::uint32_t>(bytes[offset + 2]) << 16) |
			(static_cast<std::uint32_t>(bytes[offset + 3]) << 24);
	}

	std::string fixed_string(const Bytes& bytes, std::size_t offset, std::size_t length)
	{
		if (offset + length > bytes.size()) throw std::runtime_error("truncated COFF string");
		std::size_t count = 0;
		while (count < length && bytes[offset + count] != 0) ++count;
		return { reinterpret_cast<const char*>(bytes.data() + offset), count };
	}

	std::string symbol_name(const Bytes& bytes, std::size_t offset, std::size_t string_table)
	{
		if (read_u32(bytes, offset) == 0)
		{
			const auto name_offset = read_u32(bytes, offset + 4);
			const auto start = string_table + name_offset;
			if (start >= bytes.size()) throw std::runtime_error("invalid COFF symbol string offset");
			const auto end = std::find(bytes.begin() + start, bytes.end(), 0);
			if (end == bytes.end()) throw std::runtime_error("unterminated COFF symbol name");
			return { reinterpret_cast<const char*>(bytes.data() + start), static_cast<std::size_t>(end - (bytes.begin() + start)) };
		}
		return fixed_string(bytes, offset, 8);
	}

	Coff read_coff(const std::filesystem::path& path)
	{
		std::ifstream input(path, std::ios::binary);
		if (!input) throw std::runtime_error("unable to read COFF file: " + path.string());
		Bytes bytes(std::istreambuf_iterator<char>(input), {});
		if (bytes.size() < 20) throw std::runtime_error("truncated COFF header");
		Coff result;
		result.machine = read_u16(bytes, 0);
		const auto section_count = read_u16(bytes, 2);
		const auto symbol_offset = read_u32(bytes, 8);
		const auto symbol_count = read_u32(bytes, 12);
		if (symbol_offset > bytes.size() || static_cast<std::uint64_t>(symbol_offset) + symbol_count * 18ull > bytes.size())
			throw std::runtime_error("invalid COFF symbol table range");
		const auto string_table = static_cast<std::size_t>(symbol_offset) + symbol_count * 18;
		const auto string_table_size = read_u32(bytes, string_table);
		if (string_table + string_table_size > bytes.size()) throw std::runtime_error("invalid COFF string table size");

		std::map<std::uint32_t, std::string> names_by_index;
		for (std::uint32_t index = 0; index < symbol_count;)
		{
			const auto offset = static_cast<std::size_t>(symbol_offset) + index * 18;
			const auto name = canonical_name(symbol_name(bytes, offset, string_table));
			names_by_index.emplace(index, name);
			const auto aux_count = bytes[offset + 17];
			if (aux_count > symbol_count - index - 1) throw std::runtime_error("invalid COFF auxiliary symbol count");
			if (bytes[offset + 16] == 2 || bytes[offset + 16] == 3)
				result.symbols.emplace(name, std::make_tuple(read_u32(bytes, offset + 8),
					static_cast<std::int16_t>(read_u16(bytes, offset + 12)), bytes[offset + 16]));
			index += 1 + aux_count;
		}

		for (std::uint16_t index = 0; index < section_count; ++index)
		{
			const auto header = 20 + static_cast<std::size_t>(index) * 40;
			if (header + 40 > bytes.size()) throw std::runtime_error("truncated COFF section header");
			auto section_name = fixed_string(bytes, header, 8);
			if (!section_name.empty() && section_name.front() == '/' && section_name.size() > 1)
			{
				const auto string_offset = static_cast<std::size_t>(std::stoul(section_name.substr(1)));
				const auto start = string_table + string_offset;
				if (start >= bytes.size()) throw std::runtime_error("invalid COFF section string offset");
				const auto end = std::find(bytes.begin() + start, bytes.end(), 0);
				section_name.assign(reinterpret_cast<const char*>(bytes.data() + start),
					static_cast<std::size_t>(end - (bytes.begin() + start)));
			}
			section_name = canonical_name(std::move(section_name));
			Bytes section_bytes;
			const auto raw_size = read_u32(bytes, header + 16);
			const auto raw_offset = read_u32(bytes, header + 20);
			const auto reloc_offset = read_u32(bytes, header + 24);
			const auto reloc_count = read_u16(bytes, header + 32);
			if (raw_size != 0)
			{
				if (static_cast<std::uint64_t>(raw_offset) + raw_size > bytes.size()) throw std::runtime_error("invalid COFF raw section range");
				section_bytes.assign(bytes.begin() + raw_offset, bytes.begin() + raw_offset + raw_size);
			}
			for (std::uint16_t relocation = 0; relocation < reloc_count; ++relocation)
			{
				const auto offset = static_cast<std::size_t>(reloc_offset) + relocation * 10;
				if (offset + 10 > bytes.size()) throw std::runtime_error("truncated COFF relocation");
				const auto symbol_index = read_u32(bytes, offset + 4);
				const auto target = names_by_index.find(symbol_index);
				if (target == names_by_index.end()) throw std::runtime_error("COFF relocation references an auxiliary symbol slot");
				const auto type = read_u16(bytes, offset + 8);
				const auto site = read_u32(bytes, offset);
				const auto width = type == 0x0001 ? 8u :
					(type == 0x0002 || type == 0x0003 || type == 0x0004 || type == 0x0005 ||
						type == 0x0006 || type == 0x0007 || type == 0x0008 || type == 0x0009 ||
						type == 0x000a || type == 0x0014 ? 4u : 0u);
				std::int64_t addend = 0;
				if (width != 0 && site + width <= section_bytes.size())
				{
					std::uint64_t raw_addend = 0;
					for (std::size_t byte = 0; byte < width; ++byte)
						raw_addend |= static_cast<std::uint64_t>(section_bytes[site + byte]) << (byte * 8);
					addend = width == 8 ? static_cast<std::int64_t>(raw_addend) :
						static_cast<std::int32_t>(static_cast<std::uint32_t>(raw_addend));
				}
				result.relocations[section_name].emplace_back(site, target->second, type, addend);
				if (width != 0 && site + width <= section_bytes.size())
					std::fill(section_bytes.begin() + site, section_bytes.begin() + site + width, std::uint8_t{ 0 });
			}
			result.sections.emplace(section_name, std::move(section_bytes));
		}
		return result;
	}

	void compare_omf_case(const std::wstring& source)
	{
		const auto jwasm = Assembler_path();
		const auto reference = find_omf_reference();
		if (jwasm.empty() || !std::filesystem::exists(jwasm))
		{
			Logger::WriteMessage(L"SKIP: Assembler executable unavailable; set Assembler_EXE to its path.");
			return;
		}
		if (reference.empty())
		{
			Logger::WriteMessage(L"SKIP: ml.exe and the configured 16-bit JWasm reference are unavailable.");
			return;
		}
		const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
		TemporaryDirectory temporary{ std::filesystem::temp_directory_path() / (L"Assembler-differential-omf-" + std::to_wstring(stamp)) };
		const auto& directory = temporary.path;
		std::filesystem::create_directories(directory);
		const auto input = directory / L"case.asm";
		const auto jwasm_output = directory / L"jwasm.obj";
		const auto reference_output = directory / L"ml.obj";
		{
			std::wofstream file(input);
			file << source;
		}
		const auto input_arg = L"\"" + input.wstring() + L"\"";
		const auto jwasm_args = std::wstring(L"-16 -f obj ") + input_arg + L" -o \"" + jwasm_output.wstring() + L"\"";
		const auto ml_args = reference.filename() == L"ml.exe" ?
			std::wstring(L"/nologo /c /omf /Fo\"") + reference_output.wstring() + L"\" " + input_arg :
			std::wstring(L"-c -Fo\"") + reference_output.wstring() + L"\" \"" + input.wstring() + L"\"";
		const bool jwasm_ok = run_process(jwasm, jwasm_args, directory);
		const bool reference_ok = run_process(reference, ml_args, directory);
		if (!jwasm_ok || !reference_ok)
		{
			Assert::Fail((std::wstring(L"16-bit OMF assembly failed: Assembler=") + (jwasm_ok ? L"success" : L"failure") +
				L", ml.exe=" + (reference_ok ? L"success" : L"failure")).c_str());
		}
		try
		{
			const auto actual = read_omf(jwasm_output);
			const auto expected = read_omf(reference_output);
			Assert::IsTrue(expected.sections == actual.sections, L"OMF segment contents mismatch");
			Assert::IsTrue(expected.publics == actual.publics, L"OMF public symbol mismatch");
			Assert::IsTrue(expected.externals == actual.externals, L"OMF external symbol mismatch");
			Assert::IsTrue(expected.fixups == actual.fixups, L"OMF fixup semantics mismatch");
			Assert::IsTrue(expected.public_offsets == actual.public_offsets, L"OMF public symbol section/offset mismatch");
			Assert::IsTrue(expected.start_address == actual.start_address, L"OMF start address mismatch");
		}
		catch (const std::exception& exception)
		{
			const auto message = std::wstring(exception.what(), exception.what() + std::strlen(exception.what()));
			Assert::Fail(message.c_str());
		}
	}

	std::size_t read_omf_index(const Bytes& bytes, std::size_t& offset, std::size_t end)
	{
		if (offset >= end) throw std::runtime_error("truncated OMF index");
		const auto first = bytes[offset++];
		if ((first & 0x80) == 0) return first;
		if (offset >= end) throw std::runtime_error("truncated OMF two-byte index");
		return (static_cast<std::size_t>(first & 0x7F) << 8) | bytes[offset++];
	}

	std::uint16_t read_omf_u16(const Bytes& bytes, std::size_t& offset, std::size_t end)
	{
		if (offset + 2 > end) throw std::runtime_error("truncated OMF u16");
		const auto value = read_u16(bytes, offset);
		offset += 2;
		return value;
	}

	std::string read_omf_name(const Bytes& bytes, std::size_t& offset, std::size_t end)
	{
		if (offset >= end) throw std::runtime_error("truncated OMF name length");
		const auto length = bytes[offset++];
		if (length > end - offset) throw std::runtime_error("truncated OMF name");
		std::string name(reinterpret_cast<const char*>(bytes.data() + offset), length);
		offset += length;
		return name;
	}

	Omf read_omf(const std::filesystem::path& path)
	{
		std::ifstream input(path, std::ios::binary);
		if (!input) throw std::runtime_error("unable to read OMF file: " + path.string());
		Bytes bytes(std::istreambuf_iterator<char>(input), {});
		Omf result;
		std::vector<std::string> names(1);
		std::map<std::size_t, std::string> segments;
		std::map<std::size_t, std::string> external_names;
		std::size_t last_data_segment = 0;
		std::size_t last_data_offset = 0;
		std::size_t position = 0;
		while (position < bytes.size())
		{
			if (position + 3 > bytes.size()) throw std::runtime_error("truncated OMF record header");
			const auto type = bytes[position];
			const auto length = read_u16(bytes, position + 1);
			const auto payload_start = position + 3;
			const auto record_end = payload_start + length;
			if (length < 1 || record_end > bytes.size()) throw std::runtime_error("invalid OMF record length");
			std::uint8_t checksum = 0;
			for (auto byte = position; byte < record_end; ++byte) checksum = static_cast<std::uint8_t>(checksum + bytes[byte]);
			if (checksum != 0) throw std::runtime_error("invalid OMF record checksum");
			const auto payload_end = record_end - 1;
			auto cursor = payload_start;
			if (type == 0x80)
			{
				static_cast<void>(read_omf_name(bytes, cursor, payload_end));
			}
			else if (type == 0x96)
			{
				while (cursor < payload_end) names.push_back(read_omf_name(bytes, cursor, payload_end));
			}
			else if (type == 0x98)
			{
				if (cursor >= payload_end) throw std::runtime_error("truncated OMF SEGDEF");
				const auto attributes = bytes[cursor++];
				const auto encoded_length = read_omf_u16(bytes, cursor, payload_end);
				const auto segment_length = encoded_length == 0 && (attributes & 0x02) != 0 ? 0x10000u : encoded_length;
				const auto name_index = read_omf_index(bytes, cursor, payload_end);
				const auto class_index = read_omf_index(bytes, cursor, payload_end);
				static_cast<void>(read_omf_index(bytes, cursor, payload_end));
				if (name_index >= names.size() || class_index >= names.size()) throw std::runtime_error("invalid OMF SEGDEF name index");
				const auto segment_index = segments.size() + 1;
				const auto segment_name = canonical_name(names[name_index]);
				segments.emplace(segment_index, segment_name);
				if (!result.sections.emplace(segment_name, Bytes(segment_length, 0)).second)
					throw std::runtime_error("duplicate OMF segment name in differential fixture");
			}
			else if (type == 0x8C)
			{
				while (cursor < payload_end)
				{
					const auto name = read_omf_name(bytes, cursor, payload_end);
					const auto type_index = read_omf_index(bytes, cursor, payload_end);
					static_cast<void>(type_index);
					const auto canonical = canonical_name(name);
					result.externals.insert(canonical);
					external_names.emplace(external_names.size() + 1, canonical);
				}
			}
			else if (type == 0x90 || type == 0x91)
			{
				static_cast<void>(read_omf_index(bytes, cursor, payload_end));
				const auto segment_index = read_omf_index(bytes, cursor, payload_end);
				if (segment_index != 0)
				{
					if (!segments.contains(segment_index)) throw std::runtime_error("OMF PUBDEF references an unknown segment");
					while (cursor < payload_end)
					{
						const auto name = canonical_name(read_omf_name(bytes, cursor, payload_end));
						const auto offset = read_omf_u16(bytes, cursor, payload_end);
						if (cursor >= payload_end) throw std::runtime_error("truncated OMF PUBDEF type index");
						++cursor;
						result.publics.insert(name);
						result.public_offsets.emplace(name, std::make_pair(segments.at(segment_index), offset));
					}
				}
			}
			else if (type == 0xA0 || type == 0xA1)
			{
				const auto segment_index = read_omf_index(bytes, cursor, payload_end);
				const auto data_offset = read_omf_u16(bytes, cursor, payload_end);
				const auto segment = segments.find(segment_index);
				if (segment == segments.end()) throw std::runtime_error("OMF LEDATA references an unknown segment");
				auto& data = result.sections.at(segment->second);
				const auto count = payload_end - cursor;
				if (data_offset > data.size() || count > data.size() - data_offset) throw std::runtime_error("OMF LEDATA is outside its segment");
				std::copy(bytes.begin() + cursor, bytes.begin() + payload_end, data.begin() + data_offset);
				last_data_segment = segment_index;
				last_data_offset = data_offset;
			}
			else if (type == 0x9C || type == 0x9D)
			{
				const auto section = segments.find(last_data_segment);
				if (section == segments.end()) throw std::runtime_error("OMF FIXUPP has no preceding LEDATA");
				while (cursor < payload_end)
				{
					const auto locat = bytes[cursor++];
					if ((locat & 0x80) == 0) throw std::runtime_error("OMF threaded FIXUPP is outside differential corpus");
					if (cursor >= payload_end) throw std::runtime_error("truncated OMF FIXUPP LOCAT");
					const auto site = (static_cast<std::uint32_t>(locat & 3) << 8) | bytes[cursor++];
					if (cursor >= payload_end) throw std::runtime_error("truncated OMF FIXUPP FIXDAT");
					const auto fixdat = bytes[cursor++];
					const auto target_method = fixdat & 3;
					const auto target_index = read_omf_index(bytes, cursor, payload_end);
					std::string target;
					if (target_method == 2)
					{
						const auto external = external_names.find(target_index);
						if (external == external_names.end()) throw std::runtime_error("unknown OMF external FIXUPP target");
						target = external->second;
					}
					else if (target_method == 0)
					{
						const auto segment_target = segments.find(target_index);
						if (segment_target == segments.end()) throw std::runtime_error("unknown OMF segment FIXUPP target");
						target = segment_target->second;
					}
					else throw std::runtime_error("unsupported OMF FIXUPP target method");
					if ((fixdat & 0x04) == 0) static_cast<void>(read_omf_u16(bytes, cursor, payload_end));
					const auto location = static_cast<std::uint8_t>((locat >> 2) & 0x0F);
					const auto width = location == 0 ? 1u : location == 1 || location == 4 ? 2u : location == 3 || location == 9 ? 4u : 0u;
					if (width == 0) throw std::runtime_error("unsupported OMF FIXUPP location type");
					auto& data = result.sections.at(section->second);
					const auto absolute_site = last_data_offset + site;
					if (absolute_site > data.size() || width > data.size() - absolute_site) throw std::runtime_error("OMF fixup site is outside its segment");
					std::fill_n(data.begin() + absolute_site, width, std::uint8_t{ 0 });
					const bool self_relative = (locat & 0x40) == 0;
					result.fixups.emplace_back(section->second, static_cast<std::uint32_t>(absolute_site),
						canonical_name(target), location, self_relative);
				}
			}
			else if (type == 0x8A || type == 0x8B)
			{
				if (cursor >= payload_end) throw std::runtime_error("truncated OMF MODEND");
				const auto module_type = bytes[cursor++];
				if ((module_type & 0x40) != 0)
				{
					if (cursor >= payload_end) throw std::runtime_error("truncated OMF MODEND start address");
					++cursor;
					const auto frame = read_omf_index(bytes, cursor, payload_end);
					const auto target = read_omf_index(bytes, cursor, payload_end);
					const auto offset = read_omf_u16(bytes, cursor, payload_end);
					static_cast<void>(frame);
					const auto segment = segments.find(target);
					if (segment == segments.end()) throw std::runtime_error("OMF MODEND references an unknown start segment");
					result.start_address = std::make_tuple(segment->second, offset);
				}
			}
			position = record_end;
		}
		for (auto section = result.sections.begin(); section != result.sections.end();)
			if (section->second.empty()) section = result.sections.erase(section);
			else ++section;
		return result;
	}

	std::filesystem::path find_tool(const wchar_t* name, bool x64)
	{
		wchar_t path[MAX_PATH]{};
		if (SearchPathW(nullptr, name, nullptr, MAX_PATH, path, nullptr) != 0) return path;
		std::vector<std::filesystem::path> roots;
		for (const auto* variable : { L"VCINSTALLDIR", L"VSINSTALLDIR" })
		{
			wchar_t value[4096]{};
			const auto length = GetEnvironmentVariableW(variable, value, 4096);
			if (length > 0 && length < 4096)
			{
				std::filesystem::path root(value);
				if (root.filename() == L"VC") roots.push_back(root);
				else roots.push_back(root / L"VC");
			}
		}
		for (const auto& root : roots)
		{
			const auto tools = root / L"Tools" / L"MSVC";
			if (!std::filesystem::exists(tools)) continue;
			std::vector<std::filesystem::path> versions;
			for (const auto& entry : std::filesystem::directory_iterator(tools))
				if (entry.is_directory()) versions.push_back(entry.path());
			std::sort(versions.rbegin(), versions.rend());
			for (const auto& version : versions)
				for (const auto* host : { L"Hostx64", L"HostX64", L"Hostx86", L"HostX86" })
				{
					const auto candidate = version / L"bin" / host / (x64 ? L"x64" : L"x86") / name;
					if (std::filesystem::exists(candidate)) return candidate;
				}
		}
		return {};
	}

	std::filesystem::path find_omf_reference()
	{
		const auto ml = find_tool(L"ml.exe", false);
		if (!ml.empty()) return ml;
		wchar_t configured[4096]{};
		const auto length = GetEnvironmentVariableW(L"JWASM_OMF_REFERENCE", configured, 4096);
		if (length > 0 && length < 4096 && std::filesystem::exists(configured)) return configured;
		const std::filesystem::path repository_reference =
			L"C:\\projects\\OSDev\\Project-Jarvis-C-Compiler\\external\\JWasm_v221_win32\\jwasm.exe";
		return std::filesystem::exists(repository_reference) ? repository_reference : std::filesystem::path{};
	}

	std::filesystem::path Assembler_path()
	{
		wchar_t configured[4096]{};
		const auto length = GetEnvironmentVariableW(L"Assembler_EXE", configured, 4096);
		if (length > 0 && length < 4096) return configured;
		wchar_t module_path[4096]{};
		const auto module_length = GetModuleFileNameW(nullptr, module_path, 4096);
		if (module_length == 0 || module_length == 4096) return {};
		return std::filesystem::path(module_path).parent_path().parent_path().parent_path().parent_path() /
			L"tools" / L"Debug" / L"x64" / L"Assembler.exe";
	}

	bool run_process(const std::filesystem::path& executable, const std::wstring& arguments,
		const std::filesystem::path& working_directory, std::string* captured_output)
	{
		std::wstring command = L"\"" + executable.wstring() + L"\" " + arguments;
		STARTUPINFOW startup{};
		startup.cb = sizeof(startup);
		SECURITY_ATTRIBUTES security{ sizeof(security), nullptr, TRUE };
		HANDLE read_pipe = nullptr;
		HANDLE write_pipe = nullptr;
		if (captured_output != nullptr)
		{
			if (!CreatePipe(&read_pipe, &write_pipe, &security, 0)) return false;
			SetHandleInformation(read_pipe, HANDLE_FLAG_INHERIT, 0);
			startup.dwFlags |= STARTF_USESTDHANDLES;
			startup.hStdOutput = write_pipe;
			startup.hStdError = write_pipe;
			startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
		}
		PROCESS_INFORMATION process{};
		if (!CreateProcessW(executable.c_str(), command.data(), nullptr, nullptr, captured_output != nullptr,
			CREATE_NO_WINDOW, nullptr, working_directory.c_str(), &startup, &process))
		{
			if (read_pipe != nullptr) CloseHandle(read_pipe);
			if (write_pipe != nullptr) CloseHandle(write_pipe);
			return false;
		}
		if (write_pipe != nullptr) CloseHandle(write_pipe);
		CloseHandle(process.hThread);
		if (captured_output != nullptr)
		{
			char buffer[1024];
			DWORD bytes_read = 0;
			while (ReadFile(read_pipe, buffer, sizeof(buffer), &bytes_read, nullptr) && bytes_read != 0)
				captured_output->append(buffer, bytes_read);
			CloseHandle(read_pipe);
		}
		WaitForSingleObject(process.hProcess, INFINITE);
		DWORD exit_code = 1;
		GetExitCodeProcess(process.hProcess, &exit_code);
		CloseHandle(process.hProcess);
		return exit_code == 0;
	}

	void compare_case(std::uint8_t bitness, const std::wstring& source)
	{
		const auto jwasm = Assembler_path();
		const auto reference = find_tool(bitness == 64 ? L"ml64.exe" : L"ml.exe", bitness == 64);
		if (jwasm.empty() || !std::filesystem::exists(jwasm))
		{
			Logger::WriteMessage(L"SKIP: Assembler executable unavailable; set Assembler_EXE to its path.");
			return;
		}
		if (reference.empty())
		{
			Logger::WriteMessage(bitness == 64 ? L"SKIP: ml64.exe is not installed or discoverable." : L"SKIP: ml.exe is not installed or discoverable.");
			return;
		}

		const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
		TemporaryDirectory temporary{ std::filesystem::temp_directory_path() / (L"Assembler-differential-" + std::to_wstring(stamp)) };
		const auto& directory = temporary.path;
		std::filesystem::create_directories(directory);
		const auto input = directory / L"case.asm";
		const auto jwasm_output = directory / L"jwasm.obj";
		const auto reference_output = directory / L"ml.obj";
		{
			std::wofstream file(input);
			file << source;
		}
		const auto input_arg = L"\"" + input.wstring() + L"\"";
		const auto jwasm_args = (bitness == 64 ? L"-64" : L"-32") + std::wstring(L" -f obj ") + input_arg + L" -o \"" + jwasm_output.wstring() + L"\"";
		const auto ml_args = std::wstring(L"/nologo /c ") + (bitness == 32 ? L"/coff " : L"") +
			L"/Fo\"" + reference_output.wstring() + L"\" " + input_arg;
		const bool jwasm_ok = run_process(jwasm, jwasm_args, directory);
		const bool reference_ok = run_process(reference, ml_args, directory);
		if (!jwasm_ok || !reference_ok)
		{
			Assert::Fail((std::wstring(L"Differential assembly failed: Assembler=") + (jwasm_ok ? L"success" : L"failure") +
				L", Microsoft MASM=" + (reference_ok ? L"success" : L"failure")).c_str());
		}
		try
		{
			const auto actual = read_coff(jwasm_output);
			const auto expected = read_coff(reference_output);
			Assert::AreEqual(expected.machine, actual.machine, L"COFF machine mismatch");
			Assert::AreEqual(expected.sections.size(), actual.sections.size(), L"COFF section count mismatch");
			Assert::AreEqual(expected.symbols.size(), actual.symbols.size(), L"COFF external/public symbol count mismatch");
			Assert::IsTrue(expected.symbols == actual.symbols, L"COFF external/public symbol semantics mismatch");
			Assert::IsTrue(expected.sections == actual.sections, L"COFF section names or contents mismatch");
			Assert::IsTrue(expected.relocations == actual.relocations, L"COFF relocation semantics mismatch");
		}
		catch (const std::exception& exception)
		{
			const auto message = std::wstring(exception.what(), exception.what() + std::strlen(exception.what()));
			Assert::Fail(message.c_str());
		}
	}
}

namespace AssemblerTest
{
	TEST_CLASS(DifferentialTests)
	{
	public:
		TEST_METHOD(DifferentialOmf16DataAndExternalFixup)
		{
			compare_omf_case(L"EXTRN external_value:WORD\nCODE16 SEGMENT USE16 PUBLIC 'CODE'\nPUBLIC start\nstart:\n DW external_value\n mov ax, 1234h\n jmp target\ntarget:\n ret\nCODE16 ENDS\nEND start\n");
		}

		TEST_METHOD(DifferentialCoff32InstructionsDataAndRelocations)
		{
			compare_case(32, L".386\n.model flat\nEXTERN external_value:DWORD\n.data\nPUBLIC data_value\ndata_value DWORD 1234h\n.code\nPUBLIC start\nstart PROC\n mov eax, external_value\n add eax, 2\n jnz target\n xor eax, eax\ntarget:\n ret\nstart ENDP\nEND\n");
		}

		TEST_METHOD(DifferentialCoff64InstructionsDataAndRelocations)
		{
			compare_case(64, L"EXTERN external_value:DWORD\n.data\nPUBLIC data_value\ndata_value DWORD 1234h\n.code\nPUBLIC start\nstart PROC\n mov eax, DWORD PTR [rip + external_value]\n add eax, 2\n jnz target\n xor r8d, r8d\ntarget:\n ret\nstart ENDP\nEND\n");
		}

		TEST_METHOD(DifferentialCoff64FrameUnwindMetadata)
		{
			compare_case(64, L".data\nPUBLIC data_value\ndata_value DWORD 1234h\n.code\nPUBLIC start\nstart PROC FRAME\n sub rsp, 40\n .ALLOCSTACK 40\n .ENDPROLOG\n mov eax, DWORD PTR [rip + data_value]\n add rsp, 40\n ret\nstart ENDP\nEND\n");
		}

		TEST_METHOD(IntentionalUnsupportedProcLayoutUsesExpectedDiagnostic)
		{
			verify_rejection_diagnostic(L"start PROC\nret\nstart ENDP\n", "A2024: procedure layout without FRAME remains unsupported");
		}
	};
}
