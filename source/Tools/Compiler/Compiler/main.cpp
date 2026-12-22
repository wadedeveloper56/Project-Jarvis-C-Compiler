#include "compiler/Compiler.h"

#include <iostream>
#include <string>
#include <string_view>

namespace
{
	void printUsage()
	{
		std::cout <<
			"Usage: JWcc2 [options] <input-file>...\n"
			"Compile C source files to MASM assembly. If no output file is specified, assembly is written to standard output.\n\n"
			"Target options:\n"
			"  -m16             Generate 16-bit MASM output.\n"
			"  -m32             Generate 32-bit MASM output.\n"
			"  -m64             Generate 64-bit MASM output (the default).\n\n"
			"Input and output options:\n"
			"  <input-file>     C source file to compile; multiple input files may be supplied.\n"
			"  -o <file>        Write generated assembly to <file> instead of standard output.\n"
			"  -ofile           Equivalent attached form of -o <file>.\n"
			"  -I <directory>   Add <directory> to the include-file search paths; may be repeated.\n"
			"  -Idirectory      Equivalent attached form of -I <directory>.\n"
			"  -D <definition>  Define a preprocessor macro; may be repeated. A definition may be NAME or NAME=value.\n"
			"  -Ddefinition    Equivalent attached form of -D <definition>.\n\n"
			"Warning options:\n"
			"  -Wall            Accept the all-warnings option (currently enables no additional warning classes).\n"
			"  -Wextra          Accept the extra-warnings option (currently enables no additional warning classes).\n"
			"  -Werror          Treat emitted warnings as errors.\n"
			"  -Wno-unknown-escape   Suppress unknown-escape-sequence warnings.\n"
			"  -Wno-macro-redefined  Suppress macro-redefined warnings.\n"
			"  -Wno-unused-variable Suppress unused-variable warnings.\n\n"
			"Help options:\n"
			"  -h, --help       Display this usage information.\n";
	}
}

int main(int argc, char* argv[])
{
	std::cout << "JWcc2 -- C Compiler (x86/x64) v1.00.00 (C) Copyright 2025-2026 Christopher D. Wade.\n";

	if (argc == 1)
	{
		printUsage();
		return 0;
	}

	compiler::CompilerOptions options;
	for (int index = 1; index < argc; ++index)
	{
		const std::string_view argument{ argv[index] };
		if (argument == "-h" || argument == "--help")
		{
			printUsage();
			return 0;
		}
		else if (argument == "-m16")
		{
			options.target = compiler::TargetArch::Masm16;
		}
		else if (argument == "-m32")
		{
			options.target = compiler::TargetArch::Masm32;
		}
		else if (argument == "-m64")
		{
			options.target = compiler::TargetArch::Masm64;
		}
		else if (argument == "-o" || argument == "-I" || argument == "-D")
		{
			if (index + 1 >= argc)
			{
				options.commandLineError = std::string(argument) + " requires a value";
				break;
			}

			const std::string value{ argv[++index] };
			if (argument == "-o")
			{
				options.output = value;
			}
			else if (argument == "-I")
			{
				options.includePaths.emplace_back(value);
			}
			else
			{
				options.defines.push_back(value);
			}
		}
		else if (argument.starts_with("-o") && argument.size() > 2)
		{
			options.output = std::string(argument.substr(2));
		}
		else if (argument.starts_with("-I") && argument.size() > 2)
		{
			options.includePaths.emplace_back(argument.substr(2));
		}
		else if (argument.starts_with("-D") && argument.size() > 2)
		{
			options.defines.emplace_back(argument.substr(2));
		}
		else if (argument.starts_with("-W"))
		{
			options.warningOptions.emplace_back(argument);
		}
		else if (!argument.empty() && argument.front() == '-')
		{
			options.commandLineError = std::string(argument);
			break;
		}
		else
		{
			options.inputs.emplace_back(argument);
		}
	}

	return compiler::runCompiler(options);
}
