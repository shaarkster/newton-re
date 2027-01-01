// The word chooser (recognition/WordChooser.h): which of Rosetta's guesses is
// put first, with the counts the repository has.
//
//   test_WordChooser english-words.bin			the checks
//   test_WordChooser english-words.bin guesses.txt	a choice for each line of
//       a file, "word<TAB>score<TAB>word<TAB>score..." in the order written:
//       how docs/recognition/word-chooser.md's numbers are made; after a
//       "||" another reader's, "word<TAB>chance..." (ink-reader.md's)
//   test_WordChooser english-words.bin guesses.txt then	the same, each word put
//       right by the next one ("Second thoughts"); an empty line starts afresh
#include "WordChooser.h"
#include "WordReader.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <initializer_list>
#include <string>

static int failures = 0;
#define EXPECT(cond) do { if (!(cond)) { failures++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

#if NEWTON_INKREADER
const bool kInk = true;			// (the ink reader's chooser weighs both readers' words)
#else
const bool kInk = false;
#endif

struct Guess { const char* fWord; unsigned short fScore; };

struct Ours { const char* fWord; float fChance; };

static std::string
Choose(std::initializer_list<Guess> guesses, std::initializer_list<Ours> others = {}, const char* cut = nullptr, double (*unlike)(const char*, double) = nullptr,
	   const long* heights = nullptr)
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
	SWordReader reader = {};
	reader.fUnlike = unlike;
	bool other = ChooseWord(words, scores, n, out, sizeof(out), m > 0 ? ours : nullptr, chances, m, cut, &reader, heights);
	EXPECT(n == 0 || !HaveWordChooser() || other == (strcmp(out, words[0]) != 0));
	return out;
}

static int
Lines(const char* path, bool then)
{
	FILE* f = fopen(path, "rb");
	if (f == nullptr)
		return 2;
	char line[4096], before[72] = "";
	bool waiting = false;
	UseSecondThoughts(then);
	while (fgets(line, sizeof(line), f) != nullptr)
	{
		line[strcspn(line, "\n")] = 0;
		if (line[0] == 0)
		{
			if (waiting)
				puts(before);
			waiting = false;
			puts("");
			ForgetWordBefore();
			continue;
		}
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
		const char* was;
		const char* now;
		if (SecondThought(&was, &now))
		{
			EXPECT(strcmp(was, before) == 0);
			snprintf(before, sizeof(before), "%s", now);
		}
		if (waiting)
			puts(before);
		waiting = then;
		if (then)
			strcpy(before, out);
		else
			puts(out);
	}
	if (waiting)
		puts(before);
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
		return Lines(argv[2], argc > 3);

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
	// its own best marks, not a stray one it hardly believes in
	EXPECT(Choose({{"every", 0}}) == "every");
	EXPECT(Choose({{"bmw", 472}, {"bnmw", 489}, {"bmW", 505}},
				  {{"tomorrow", -3.71f}, {"tomorrow.", -6.69f}, {"tomorrow'", -12.26f}}) == "tomorrow");
#if NEWTON_INKREADER
	// the ink reader's own rules (its package/rules.inc): numbers, a lone I, the
	// words of a number Rosetta hardly believes, and those joined to one
	EXPECT(Choose({{"19705", 0}, {"1970s", 90}}, {{"1970s", -1}}) == "1970s");
	EXPECT(Choose({{"305", 0}}, {{"30s", 1}}) == "30s");
	EXPECT(Choose({{"305", 0}}, {{"so", 1}}) == "305");
	EXPECT(Choose({{"305", 120}}, {{"so", 1}}) == "so");		// (weighed: the reader is sure, Rosetta not quite)
	EXPECT(Choose({{"50", 0}, {"5O", 91}}, {{"so", 1.36f}, {"So", 0.68f}, {"To", 0.65f}}) == "50");
	// both have it first
	EXPECT(Choose({{"Tablet", 187}, {"tablet", 200}}, {{"Tablet", -9.7f}, {"Talk", -10.28f}, {"Tat", -10.61f}}) == "Tablet");
	EXPECT(Choose({{"305", 0}}, {{"so", -1}}) == "305");		// a number Rosetta is sure of, and the reader is not
	EXPECT(Choose({{"12/24/2026", 300}}, {{"wanted", 3}}) == "12/24/2026");
	EXPECT(Choose({{"10%", 105}}, {{"too", -3.36f}, {"to", -4.23f}, {"10%", -5}}) == "10%");
	EXPECT(Choose({{".", 120}, {"i", 497}}, {{"I", 2.68f}, {"i", 1.02f}, {"a", 0.9f}}) == ".");
	// (a pen's words, 2026-12-26: the chooser's first weights had "Surprise")
	EXPECT(Choose({{"surprises", 120}, {"surpriseg", 318}}, {{"Surprises", -4.52f}, {"surprises", -6.98f}, {"Surprise", -14.21f}}) == "surprises");
	EXPECT(Choose({{"SOs", 60}}, {{"sos", -9}}) == "50s");
	EXPECT(Choose({{"1450s", 31}, {"MSDS", 46}}, {{"1950s", -1.3f}, {"1950s.", -7.7f}}) == "1950s");
	EXPECT(Choose({{"zoos", 296}, {"zoeos", 318}}, {{"2010s.", -1.2f}}) == "2010s.");
	EXPECT(Choose({{"1", 0}}, {{"I", 4.4f}}) == "I");
	EXPECT(Choose({{"#00.", 464}}, {{"too.", -2.7f}}) == "too.");
	// "go" for a digit and a degree sign: when the reader is sure and Rosetta has it near
	EXPECT(Choose({{"9\xa1", 0}, {"go", 31}, {"90", 76}}, {{"go", 3.2f}, {"so", 1}}) == "go");
	EXPECT(Choose({{"9\xa1", 0}, {"go", 31}}, {{"go", 1.9f}}) == "9\xa1");
	EXPECT(Choose({{"9\xa1", 0}, {"go", 131}}, {{"go", 3.2f}}) == "9\xa1");
	EXPECT(Choose({{"9\xa1", 0}, {"gq", 31}}, {{"gq", 3.2f}}) == "9\xa1");
	EXPECT(Choose({{"90\xa1", 0}, {"go", 31}}, {{"go", 3.2f}}) == "90\xa1");
	EXPECT(Choose({{"Megas", 273}}, {{"these,", -4.6f}}, "the gas") == "the gas");
	EXPECT(strcmp(WordBefore(), "") == 0);
	EXPECT(Choose({{"sun", 0}}, {{"son", -5}}, "so on") == "sun");
	EXPECT(Choose({{"????", 990}}, {{"son", 5}}, "so on") == "????");
	// an acronym Rosetta is sure of, when the reader reads nothing well
	EXPECT(Choose({{"AW0L", 0}, {"AWOL", 15}, {"Awol", 120}}, {{"two", -7.1f}}) == "AWOL");
	EXPECT(Choose({{"suppoosed", 0}}, {{"supposed", -6.1f}}) == "supposed");
	// capitals inside a sentence: by the first letter's height beside the others', or as the reader has it; no names
	const long none[] = {0, 0}, low[] = {60, 100}, high[] = {100, 100};
	const auto after = [&](const char* before, const char* rosettas, const char* ours, const long* heights) {
		ForgetWordBefore();
		Choose({{before, 0}});
		return Choose({{rosettas, 0}}, {{ours, 3}}, nullptr, nullptr, heights); };
	EXPECT(after("The", "Sun", "sun", none) == "sun" && after("The", "Sun", "Sun", low) == "sun" && after("The", "Climb", "Climb", low) == "climb");
	EXPECT(after("The", "Climb", "climb", high) == "Climb" && after("The", "Sun", "Sun", none) == "Sun");
	EXPECT(after("go.", "Sun", "sun", none) == "Sun" && after("\"go.\"", "Sun", "sun", none) == "Sun" && after("????", "Sun", "sun", nullptr) == "Sun");
	EXPECT(after("in", "Paris", "paris", none) == "Paris" && after("the", "NASA", "nasa", none) == "NASA");
	ForgetWordBefore();
	EXPECT(Choose({{"Sun", 0}}, {{"sun", 3}}, nullptr, nullptr, none) == "Sun");		// (a sentence's first, or another paragraph's)
	ForgetWordBefore();
#endif
	// a word it is sure of, over a repair it does not have; the repair when it is unsure
	for (float best : {4.39f, -6.f})
	{
		ForgetWordBefore();
		EXPECT(Choose({{"spare", 0}}) == "spare");
		EXPECT(Choose({{"6ne.", 200}, {"bne.", 200}, {"0ne.", 273}, {"fne.", 307}, {"6se.", 318}, {"brie.", 329}},
					  {{"one.", best}, {"one,", best - 3.73f}, {"one", best - 3.83f}}) == (best > 0 || kInk ? "one." : "me."));
	}
	ForgetWordBefore();
	// Rosetta's letters with an accent or a mark no English word has are no better than
	// other letters that are no word; without another reader they are left
	EXPECT(Choose({{"on", 0}}) == "on");
	EXPECT(Choose({{"cmnersah\x9ds", 91}}, {{"conversations", -0.8f}, {"conversations,", -5.1f}}) == "conversations");
	EXPECT(Choose({{"cmnersah\x9ds", 91}}) == "cmnersah\x9ds");
	// a number or a mark Rosetta is sure of stands, when the other reader is not sure
	// close guesses told apart by the writer's own letters; not a number, nor one that cannot be drawn
	const auto sun = [](const char* s, double) { return strcmp(s, "sun") == 0 ? 0.1 : 0.5; };
	const auto son = [](const char* s, double) { return strcmp(s, "son") == 0 ? 0.1 : 0.5; };
	EXPECT(Choose({{"son", 100}, {"sun", 110}}, {{"son", -0.8f}, {"sun", -0.8f}}, nullptr, sun) == (kInk ? "sun" : "son"));
	EXPECT(Choose({{"son", 100}, {"sun", 110}}, {{"son", -0.8f}, {"sun", -0.8f}}, nullptr, son) == "son");
	EXPECT(Choose({{"son", 100}, {"sun", 110}}, {{"son", -0.8f}, {"sun", -0.8f}}, nullptr, [](const char*, double) { return -1.; })
		== Choose({{"son", 100}, {"sun", 110}}, {{"son", -0.8f}, {"sun", -0.8f}}));
	EXPECT(Choose({{"son", 100}, {"sun", 110}}, {}, nullptr, son) == Choose({{"son", 100}, {"sun", 110}}));
	ForgetWordBefore();
	EXPECT(Choose({{"2,", 34}, {"I,", 300}}, {{"I,", -0.4f}, {"Q,", -1.3f}}) == "2,");
	EXPECT(Choose({{"?", 0}}, {{"I", -0.7f}, {"?", -1}}) == "?");
	EXPECT(Choose({{"????", 990}}, {{"the", 4}}) == "????");
	// what is left as ink: a long word but for a slip is mended, others are not
	EXPECT(Choose({{"recgaize", 949}, {"recgnize", 949}}, {{"renie", -4.39f}}) == "recognize");
	EXPECT(Choose({{"recgaize", 949}, {"recgnize", 949}}) == "recognize");
	EXPECT(Choose({{"recgaize", 949}}) == "recgaize");
	EXPECT(Choose({{"Stanyen", 949}}) == "Stanyen");
	EXPECT(Choose({{"wates", 949}}) == "wates");

	// second thoughts: the word before put right by this one
	const char* was;
	const char* now;
	char right[80];
	ForgetWordBefore();
	EXPECT(Choose({{"fire", 0}, {"fine", 30}}) == "fire" && Choose({{"day", 0}}) == "day" && !SecondThought(&was, &now));	// off
	UseSecondThoughts(true);
	EXPECT(UsingSecondThoughts());
	ForgetWordBefore();
	EXPECT(Choose({{"fire", 0}, {"fine", 30}}) == "fire");
	EXPECT(!SecondThought(&was, &now));
	EXPECT(Choose({{"day", 0}}) == "day");
	EXPECT(SecondThought(&was, &now) && strcmp(was, "fire") == 0 && strcmp(now, "fine") == 0);
	EXPECT(strcmp(WordBefore(), "day") == 0);
	EXPECT(Choose({{"today", 0}}) == "today");
	EXPECT(!SecondThought(&was, &now));
	// a password, or a word no one may see, in between: nothing to put right
	ForgetWordBefore();
	EXPECT(Choose({{"fire", 0}, {"fine", 30}}) == "fire");
	ForgetWordBefore();
	EXPECT(Choose({{"day", 0}}) == "day");
	EXPECT(!SecondThought(&was, &now));
	// a number and a drawing before it are as they were
	ForgetWordBefore();
	EXPECT(Choose({{"1.5", 361}, {"l.5", 365}}) == "1.5");
	EXPECT(Choose({{"????", 990}}) == "????" && !SecondThought(&was, &now));
	EXPECT(Choose({{"day", 0}}) == "day" && !SecondThought(&was, &now));
	// nor is a word made a worse one, or given other marks
	ForgetWordBefore();
	EXPECT(Choose({{"captain", 0}, {"cqptai7", 1}, {"captain.", 1}}) == "captain");
	EXPECT(Choose({{"brought", 0}}) == "brought" && !SecondThought(&was, &now));
	EXPECT(Choose({{"him", 0}}) == "him" && !SecondThought(&was, &now));
	// put right on the page only if it is there as it was written
	RememberSecondThought("ruin", "rain", "fell");
	EXPECT(!TakeSecondThought("ruin", "down", right, sizeof(right)));
	EXPECT(TakeSecondThought("ruin", "fell", right, sizeof(right)) && strcmp(right, "rain") == 0);
	EXPECT(!TakeSecondThought("ruin", "fell", right, sizeof(right)));	// once
	RememberSecondThought("ruin", "rain", "fell");
	EXPECT(TakeSecondThought("Ruin", "fell", right, sizeof(right)) && strcmp(right, "Rain") == 0);	// the page's capital
	RememberSecondThought("ruin", "rain", "fell");
	EXPECT(!TakeSecondThought("run", "fell", right, sizeof(right)));		// the writer has changed it
	EXPECT(!TakeSecondThought("ruin", "fell", right, sizeof(right)));		// ... and that was its turn
	// two read before either is written, in their order; more than are kept
	RememberSecondThought("ruin", "rain", "fell");
	RememberSecondThought("fell", "fall", "dawn");
	EXPECT(TakeSecondThought("ruin", "fell", right, sizeof(right)));
	EXPECT(TakeSecondThought("fell", "dawn", right, sizeof(right)) && strcmp(right, "fall") == 0);
	for (int i = 0; i < 20; i++)
		RememberSecondThought("ruin", "rain", i < 12 ? "old" : "new");
	EXPECT(!TakeSecondThought("ruin", "old", right, sizeof(right)));
	EXPECT(TakeSecondThought("ruin", "new", right, sizeof(right)));
	UseSecondThoughts(false);
	EXPECT(Choose({{"fire", 0}, {"fine", 30}}) == "fire" && Choose({{"day", 0}}) == "day" && !SecondThought(&was, &now));

	// "Underline words it is unsure of": how far ahead the chosen word is, and the note of it for the page
	{
		auto Sure = [](std::initializer_list<Guess> guesses, std::initializer_list<Ours> others) {
			const char* ours[16];
			float chances[16];
			char* words[16];
			unsigned short scores[16];
			char out[72];
			long n = 0, m = 0;
			for (const Guess& g : guesses)
				words[n] = (char*) g.fWord, scores[n++] = g.fScore;
			for (const Ours& o : others)
				ours[m] = o.fWord, chances[m++] = o.fChance;
			double ahead = 0;
			ForgetWordBefore();
			ChooseWord(words, scores, n, out, sizeof(out), m > 0 ? ours : nullptr, chances, m, nullptr, nullptr, nullptr, &ahead);
			return ahead;
		};
		EXPECT(Sure({{"day", 0}, {"dry", 200}}, {}) == kNotWeighed);
		if (kInk)
		{
			// (both readers sure of one word; each sure of another; capitals and marks are no other word)
			EXPECT(Sure({{"day", 0}, {"dry", 300}}, {{"day", -0.1f}, {"dry", -8}}) > kUnsureAhead);
			EXPECT(Sure({{"clay", 0}, {"day", 60}}, {{"day", -0.9f}, {"clay", -1.0f}}) <= kUnsureAhead);
			EXPECT(Sure({{"day", 0}, {"Day", 5}, {"day.", 9}}, {{"day", -0.1f}}) > kUnsureAhead);
		}
		NoteSureness("off", 0);
		EXPECT(!TakeDoubt("off"));					// the underline is off: nothing is noted
		UseUnsureMarks(true);
		NoteSureness("Day", 0);
		NoteSureness("sun", kUnsureAhead + 1);
		EXPECT(TakeDoubt("day") && !TakeDoubt("day"));		// the page's capital; once
		EXPECT(!TakeDoubt("sun") && !TakeDoubt("son"));
		for (int i = 0; i < 9; i++)
			NoteSureness(i == 4 ? "old" : "new", 0);		// only the last four are kept
		EXPECT(!TakeDoubt("old") && TakeDoubt("new"));
		NoteSureness("to", 0);
		NoteSureness("to", kUnsureAhead + 1);				// the newest says
		EXPECT(!TakeDoubt("to"));
		UseUnsureMarks(false);
		EXPECT(!TakeDoubt("new"));
	}

	printf("word chooser: %d failures\n", failures);
	return failures != 0;
}
