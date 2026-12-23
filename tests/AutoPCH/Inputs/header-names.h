#define HEADER_MACRO 1
int header_value(void) __attribute__((deprecated));
int header_value(void) { return 1; }
