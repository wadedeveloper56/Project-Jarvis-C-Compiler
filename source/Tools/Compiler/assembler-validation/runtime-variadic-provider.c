#include <stdarg.h>
int consume_signed(int first, int second, int third, int fourth, ...) { va_list args; va_start(args, fourth); int value = va_arg(args, int); va_end(args); return value; }
int consume_unsigned(int first, int second, int third, int fourth, ...) { va_list args; va_start(args, fourth); unsigned int value = va_arg(args, unsigned int); va_end(args); return (int)value; }
