#include <jwlink2/driver/Driver.h>

#include <iostream>
#include <string_view>
#include <vector>

namespace
{
    void write_diagnostic(std::string_view text)
    {
        std::cerr << text << '\n';
    }
}

int main(int argc, char* argv[])
{
    std::vector<std::string_view> arguments;
    arguments.reserve(argc > 1 ? static_cast<std::size_t>(argc - 1) : 0);
    for (int i = 1; i < argc; ++i) arguments.emplace_back(argv[i]);
    return jwlink2::Driver::run(arguments, write_diagnostic);
}
