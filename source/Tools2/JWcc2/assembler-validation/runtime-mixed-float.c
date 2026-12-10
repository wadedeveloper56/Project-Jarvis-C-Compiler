double mixed_sum(int first, double second, int third, double fourth, double fifth) { return second + fourth + fifth; }
int main(void) { return mixed_sum(1, 2.0, 3, 4.0, 5.0) == 11.0 ? 0 : 9; }
