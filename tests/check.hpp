#pragma once
#include <cstdio>
#include <cstdlib>
static int checks = 0;
#define CHECK(ok) do { checks++; if (!(ok)) { printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #ok); exit(1); } } while (0)
