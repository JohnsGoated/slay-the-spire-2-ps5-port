#pragma once
// A GDExtension that is linked into the program: file name part, the entry symbol it would export, and the function.
struct PS5Library {
	const char *name, *entry;
	void *function;
};
