#pragma once

#include <cstdio>
#include <vector>

struct Test {
	const char *name;
	void (*run)();
};

inline std::vector<Test> tests;
inline int failures = 0;

struct Register {
	Register(const char *name, void (*run)()) { tests.push_back({name, run}); }
};

#define TEST(name) \
	static void name(); \
	static const Register register_##name(#name, name); \
	static void name()

#define CHECK(...) \
	do { \
		if (!(__VA_ARGS__)) { \
			failures++; \
			printf("  %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__); \
		} \
	} while (0)

int main() {
	int failed = 0;
	for (const Test &test : tests) {
		const int before = failures;
		test.run();
		printf("%s %s\n", failures == before ? "ok  " : "FAIL", test.name);
		failed += failures != before;
	}
	printf("%zu tests, %d failed\n", tests.size(), failed);
	return failed != 0;
}
