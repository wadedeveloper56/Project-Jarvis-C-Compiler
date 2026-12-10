int consume_signed(int first, int second, int third, int fourth, ...);
int consume_unsigned(int first, int second, int third, int fourth, ...);
int invoke_signed(void) { return consume_signed(1, 2, 3, 4, (signed char)-1); }
int invoke_unsigned(void) { return consume_unsigned(1, 2, 3, 4, (unsigned int)-1); }
int main(void) { return invoke_signed() == -1 && invoke_unsigned() == -1 ? 0 : 11; }
