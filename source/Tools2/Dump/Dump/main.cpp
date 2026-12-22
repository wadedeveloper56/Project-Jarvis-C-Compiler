#include <iostream>
#include <dumplib/dumplib.hpp>

using namespace std;

int main(int argc, char* argv[])
{
    return dumplib::Driver::run(argc, argv, cout, cerr);
}
