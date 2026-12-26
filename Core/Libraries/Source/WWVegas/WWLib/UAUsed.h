#pragma once
// UA build, self-test only: which game files are opened and which models and pictures are really drawn.
// Off (one test of a bool) unless the self-test script says "used on"; "used" writes the list.
// Lines of the list: file <archive> <name> <times opened> | tex <name> <frames drawn> | mesh <container.mesh> <frames drawn>
#include <fstream>
#include <map>
#include <mutex>
#include <string>

struct UAUsed
{
	struct Entry { unsigned int count = 0; unsigned int frame = ~0u; };

	static inline bool On = false;

	static void file(const char *archive, const char *name)
	{
		if (On && name)
			add(std::string("file ") + (archive ? archive : "?") + "\t" + name, nullptr);
	}

	static void drawn(const char *kind, const char *name, unsigned int frame)
	{
		if (On && name && name[0])
			add(std::string(kind) + "\t" + name, &frame);
	}

	static void write(const char *path)
	{
		std::lock_guard<std::mutex> hold(lock());
		std::ofstream out(path);
		for (const auto &e : list())
			out << e.first << '\t' << e.second.count << '\n';
	}

private:
	static std::mutex &lock() { static std::mutex m; return m; }		// pictures are read by a thread of their own
	static std::map<std::string, Entry> &list() { static std::map<std::string, Entry> l; return l; }

	static void add(const std::string &key, const unsigned int *frame)
	{
		std::lock_guard<std::mutex> hold(lock());
		Entry &e = list()[key];
		if (frame && e.frame == *frame)
			return;
		if (frame)
			e.frame = *frame;
		++e.count;
	}
};
