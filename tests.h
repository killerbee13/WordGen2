#ifndef TESTS_H
#define TESTS_H

#include "interpolate.h"
#include <istream>
#include <string>

bool test_file(std::istream& tfile, const bytecode_machine& BM);

void testRE(std::istream& tfile);

void check_tokenizer(std::istream& data);

#endif // TESTS_H
