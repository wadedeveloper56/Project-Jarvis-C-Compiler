#include "jwcc2/Compiler.h"

#include <string>
#include <string_view>

int main(int argc, char* argv[])
{
	jwcc2::CompilerOptions options;
	for (int index = 1; index < argc; ++index)
	{
		const std::string_view argument{ argv[index] };
		if (argument == "-m16")
		{
			options.target = jwcc2::TargetArch::Masm16;
		}
		else if (argument == "-m32")
		{
			options.target = jwcc2::TargetArch::Masm32;
		}
		else if (argument == "-m64")
		{
			options.target = jwcc2::TargetArch::Masm64;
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

	return jwcc2::runCompiler(options);
}
