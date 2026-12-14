#include <iostream>
#include <dumplib/dumplib.hpp>

int main(int argc, char* argv[])
{
    return dumplib::Driver::run(argc, argv, std::cout, std::cerr);
}
