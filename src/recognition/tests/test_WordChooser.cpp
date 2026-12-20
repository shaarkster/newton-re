// The word chooser (recognition/WordChooser.h): which of Rosetta's guesses is
// put first, with the counts the repository has.
//
//   test_WordChooser english-words.bin			the checks
//   test_WordChooser english-words.bin guesses.txt	a choice for each line of
//       a file, "word<TAB>score<TAB>word<TAB>score..." in the order written:
//       how docs/recognition/word-chooser.md's numbers are made; after a
//       "||" another reader's, "word<TAB>chance..." (ink-reader.md's)
#include "WordChooser.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <initializer_list>
#include <string>

static int failures = 0;
#define EXPECT(cond) do { if (!(cond)) { failures++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

struct Guess { const char* fWord; unsigned short fScore; };

struct Ours { const char* fWord; float fChance; };

static std::string
Choose(std::initializer_list<Guess> guesses, std::initializer_list<Ours> others = {})
{
	const char* ours[16];
	float chances[16];
	long m = 0;
	for (const Ours& o : others)
	{
		ours[m] = o.fWord;
		chances[m++] = o.fChance;
	}
	char* words[16];
	unsigned short scores[16];
	long n = 0;
	for (const Guess& g : guesses)
	{
		words[n] = (char*) g.fWord;
		scores[n++] = g.fScore;
	}
	char out[72];
	bool other = ChooseWord(words, scores, n, out, sizeof(out), m > 0 ? ours : nullptr, chances, m);
	EXPECT(n == 0 || !HaveWordChooser() || other == (strcmp(out, words[0]) != 0));
	return out;
}

static int
Lines(const char* path)
{
	FILE* f = fopen(path, "rb");
	if (f == nullptr)
		return 2;
	char line[4096];
	while (fgets(line, sizeof(line), f) != nullptr)
	{
		line[strcspn(line, "\n")] = 0;
		char* words[16];
		unsigned short scores[16];
		const char* ours[16];
		float chances[16];
		long n = 0, m = 0;
		bool other = false;
		for (char* p = strtok(line, "\t"); p != nullptr && n < 16 && m < 16; p = strtok(nullptr, "\t"))
		{
			if (strcmp(p, "||") == 0)
			{
				other = true;
				continue;
			}
			char* s = strtok(nullptr, "\t");
			if (s == nullptr)
				break;
			if (other)
			{
				ours[m] = p;
				chances[m++] = (float) atof(s);
				continue;
			}
			words[n] = p;
			scores[n++] = (unsigned short) atoi(s);
		}
		char out[72];
		ChooseWord(words, scores, n, out, sizeof(out), m > 0 ? ours : nullptr, chances, m);
		puts(out);
	}
	fclose(f);
	return 0;
}

int
main(int argc, char** argv)
{
	EXPECT(!LoadWordChooser("/nonexistent"));
	EXPECT(!HaveWordChooser());
	EXPECT(Choose({{"son", 0}, {"sun", 31}}) == "");		// no counts, no choice
	if (argc < 2 || !LoadWordChooser(argv[1]))
	{
		fprintf(stderr, "cannot read %s\n", argc < 2 ? "(no file named)" : argv[1]);
		return 1;
	}
	EXPECT(!UsingWordChooser());
	UseWordChooser(true);
	EXPECT(UsingWordChooser());
	if (argc > 2)
		return Lines(argv[2]);

	// the word that follows the one before it
	EXPECT(strcmp(WordBefore(), "<s>") == 0);
	EXPECT(Choose({{"The", 0}, {"the", 76}}) == "The");
	EXPECT(strcmp(WordBefore(), "the") == 0);
	EXPECT(Choose({{"son", 0}, {"Son", 15}, {"sun", 31}, {"Sun", 46}}) == "sun");
	EXPECT(Choose({{"is", 0}, {"iS", 200}}) == "is");
	EXPECT(Choose({{"in", 46}, {"ir", 446}}) == "in");
	EXPECT(Choose({{"using", 31}}) == "using");
	EXPECT(Choose({{"Me", 161}, {"the", 174}, {"The", 238}}) == "the");
	// a word a slip away from the guesses, with the first one's capital and mark
	EXPECT(Choose({{"coontry.", 225}, {"cooutry.", 250}}) == "country.");
	EXPECT(strcmp(WordBefore(), "<s>") == 0);
	EXPECT(Choose({{"Eood", 91}, {"EoOd", 161}}) == "Good");
	// a word the Newton's lists have is left alone, common or not
	EXPECT(Choose({{"delayed", 31}, {"delaYed", 174}}) == "delayed");
	// a number, a drawing and nothing are as they were
	EXPECT(Choose({{"1.5", 361}, {"l.5", 455}}) == "1.5");
	EXPECT(Choose({{"????", 990}}) == "????");
	EXPECT(strcmp(WordBefore(), "") == 0);
	EXPECT(Choose({}) == "");
	ForgetWordBefore();
	EXPECT(strcmp(WordBefore(), "<s>") == 0);

	// with another reader's readings: a word only it has, when it is sure and
	// Rosetta is not; not when Rosetta is sure; a word both have over either's first
	EXPECT(Choose({{"Me", 400}, {"Mc", 420}}, {{"the", 4.4f}, {"The", -4}}) == "the");
	EXPECT(Choose({{"went", 0}, {"wenf", 200}}, {{"cogent", -6}, {"cant", -6.2f}}) == "went");
	EXPECT(Choose({{"flushed", 91}, {"flashed", 120}}, {{"flashed", -0.2f}, {"flushed", -4}}) == "flashed");
	// what it does not say in so many letters counts as said
	EXPECT(Choose({{"Well.", 60}, {"Wall.", 60}}, {{"well", 1}}) == "Well.");
	// a number or a mark stands, whatever it and the words around say
	EXPECT(Choose({{"2,", 134}, {"I,", 300}}, {{"I,", 0.4f}, {"Q,", -1.3f}}) == "2,");
	EXPECT(Choose({{"?", 0}}, {{"I", -0.7f}, {"?", -1}}) == "?");
	EXPECT(Choose({{"????", 990}}, {{"the", 4}}) == "????");

	printf("word chooser: %d failures\n", failures);
	return failures != 0;
}
