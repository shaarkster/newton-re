// The examples of the writer's hand (recognition/WordExamples.h): what is kept,
// what is not, and a full, damaged or unwritable file.
//
//   test_WordExamples folder		(it writes "examples-test.store.examples" there)
#include "WordExamples.h"
#include "WordReader.h"

#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#ifndef _WIN32
#include <sys/stat.h>
#endif

static int failures = 0;
#define EXPECT(cond) do { if (!(cond)) { failures++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static std::vector<WordExample> gRead;
static long
Read(const std::string& path)
{
	gRead.clear();
	return HostExamplesRead(path.c_str(), [](void*, const WordExample& w) { gRead.push_back(w); }, nullptr);
}

// one word of two strokes, the second with a jump too long for a step
static void
Note(unsigned long key, bool underlined, const char* written)
{
	WordReaderPoint points[203];
	for (int i = 0; i < 200; i++)
		points[i] = { 10 + i * 0.5f, 20 - i * 0.25f, 0 };
	points[200] = { 500, 600, 0 };
	points[201] = { 900, 5, 0 };
	points[202] = { 901, 6, 0 };
	const long counts[2] = { 200, 3 };
	HostExampleInk(key, points, counts, 2);
	char first[] = "day", second[] = "dry";
	char* words[2] = { first, second };
	const unsigned short scores[2] = { 0, 60 };
	const char* ours[1] = { "clay" };
	const float chances[1] = { -1.5f };
	HostExampleGuesses(key, underlined, words, scores, 2, ours, chances, 1, written);
}

static unsigned long
Key(bool sampled, unsigned long from)
{
	while (HostExampleSampled(from) != sampled)
		from++;
	return from;
}

static std::string
Bytes(const std::string& path)
{
	std::string s;
	FILE* f = fopen(path.c_str(), "rb");
	for (int c; f != nullptr && (c = getc(f)) != EOF; )
		s += (char) c;
	if (f != nullptr)
		fclose(f);
	return s;
}

static void
Put(const std::string& path, const std::string& s)
{
	FILE* f = fopen(path.c_str(), "wb");
	fwrite(s.data(), 1, s.size(), f);
	fclose(f);
}

int
main(int argc, char** argv)
{
	const std::string store = std::string(argc > 1 ? argv[1] : ".") + "/examples-test.store", path = store + ".examples";
	HostExamplesSetFile(store.c_str());
	HostExamplesForget();

	// off: nothing
	Note(1, true, "day");
	HostExampleSettle(1, "day");
	EXPECT(Read(path) == 0 && Bytes(path).empty());

	HostKeepExamples(true);
	// about 1 in 20 is sampled
	long sampled = 0;
	for (unsigned long k = 0; k < 40000; k++)
		sampled += HostExampleSampled(k * 7919);
	EXPECT(sampled > 1700 && sampled < 2300);

	Note(1, true, "day");
	EXPECT(HostExampleWaiting(1) && Read(path) == 0);		// not before it has settled
	HostExampleSettle(1, "Day");							// left alone, capitals apart
	EXPECT(!HostExampleWaiting(1));
	Note(2, true, "day");
	HostExampleSettle(2, "clay");							// picked: the reader's guess
	Note(3, true, "day");
	HostExampleSettle(3, "dog");							// retyped: no truth in it
	const unsigned long in = Key(true, 100), out = Key(false, 100);
	Note(in, false, "day");
	HostExampleSettle(in, "dry");
	Note(out, false, "day");
	EXPECT(!HostExampleWaiting(out));
	HostExampleSettle(out, "day");
	EXPECT(Read(path) == 3 && gRead.size() == 3);
	EXPECT(!gRead[0].fPicked && gRead[0].fUnderlined && strcmp(gRead[0].fWritten, "day") == 0 && strcmp(gRead[0].fFinal, "Day") == 0);
	EXPECT(gRead[1].fPicked && gRead[1].fUnderlined && strcmp(gRead[1].fFinal, "clay") == 0);
	EXPECT(gRead[2].fPicked && !gRead[2].fUnderlined && strcmp(gRead[2].fFinal, "dry") == 0);
	EXPECT(gRead[0].fStrokes == 2 && gRead[0].fPoints == 203 && gRead[0].fFirstX == 80 && gRead[0].fFirstY == 160
		&& gRead[0].fLastX == 7208 && gRead[0].fLastY == 48);
#ifndef _WIN32
	struct stat st;
	EXPECT(stat(path.c_str(), &st) == 0 && (st.st_mode & 0777) == 0600);
#endif

	// cut short, and damaged: what is before stays, and more can be added
	const std::string whole = Bytes(path);
	Put(path, whole.substr(0, whole.size() - 5));
	HostExamplesSetFile(store.c_str());
	EXPECT(Read(path) == 2);
	Note(4, true, "dry");
	HostExampleSettle(4, "dry");
	EXPECT(Read(path) == 3 && strcmp(gRead[2].fFinal, "dry") == 0);
	std::string bad = whole;
	bad[whole.size() / 2] ^= 0x55;
	Put(path, bad);
	HostExamplesSetFile(store.c_str());
	EXPECT(Read(path) < 3);
	Put(path, "rubbish");
	HostExamplesSetFile(store.c_str());
	EXPECT(Read(path) == 0);
	Note(5, true, "day");
	HostExampleSettle(5, "day");
	EXPECT(Read(path) == 1);

	Note(7, true, "day");
	HostExampleSettle(7, "dairy", true);					// put right by hand: none of the guesses
	EXPECT(Read(path) == 2 && gRead[1].fPicked && strcmp(gRead[1].fWritten, "day") == 0 && strcmp(gRead[1].fFinal, "dairy") == 0);

	// full: the oldest go
	for (unsigned long k = 1000; k < 1000 + kMostExamples + 50; k++)
	{
		Note(k, true, "day");
		HostExampleSettle(k, k < 1100 ? "dry" : "day");
	}
	const long n = Read(path);
	EXPECT(n <= kMostExamples && n >= kMostExamples * 8 / 10 && (long) Bytes(path).size() <= kMostExampleBytes);
	EXPECT(!gRead.back().fPicked);

	HostExamplesForget();
	EXPECT(Bytes(path).empty() && Read(path) == 0);
	// a writing of the whole file cut off in the middle leaves a second one: gone too
	Put(path + ".new", "ink");
	HostExamplesForget();
	EXPECT(Bytes(path + ".new").empty());
	Put(path + ".new", "ink");
	HostExamplesSetFile(store.c_str());
	EXPECT(Bytes(path + ".new").empty());
	// unwritable: nothing happens
	HostExamplesSetFile((std::string(argc > 1 ? argv[1] : ".") + "/no-such-folder/x").c_str());
	Note(6, true, "day");
	HostExampleSettle(6, "day");
	EXPECT(Read(std::string(argc > 1 ? argv[1] : ".") + "/no-such-folder/x.examples") == 0);

	printf("word examples: %d failures\n", failures);
	return failures != 0;
}
