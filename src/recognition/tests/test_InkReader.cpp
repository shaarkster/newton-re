// Our own handwriting reader (recognition/InkReader.h) with a network small
// enough to write down here: it reads an "o" for each stroke begun, so what
// comes out is known.  The real one is not in the repository.
//
//   test_InkReader <folder>
//
// leaves the network and a word list in the folder, as model.bin and
// words.tsv, for host.NewtonWordsBy; the damaged ones are made there too.
#include "../InkReader.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

static int failures = 0;
#define EXPECT(cond) do { if (!(cond)) { failures++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static std::string gFolder;

static void
PutLong(std::string& s, uint32_t v)
{
	for (int shift = 24; shift >= 0; shift -= 8)
		s += (char) (v >> shift);
}

static void
PutFloat(std::string& s, float v)
{
	uint32_t bits;
	memcpy(&bits, &v, sizeof(bits));
	PutLong(s, bits);
}

// Two letters, one layer, one cell each way.  Only the forwards cell does
// anything: its new value is the "a stroke starts" input's, the one before
// forgotten.  The letter o is likely where that is, no letter elsewhere.
static std::string
TinyModel()
{
	std::string s = "NINK";
	for (uint32_t v : { 1u, 2u, 1u, 1u, 3u })		// version, letters, hidden, layers, inputs
		PutLong(s, v);
	s += "ox";
	// by input (right, down, starts), by state, the biases; each input, forget, cell, output
	static const float forwards[] = { 0, 0, 0, 0,  0, 0, 0, 0,  0, 0, 5, 0,  0, 0, 0, 0,  20, -20, 0, 20 };
	for (float v : forwards)
		PutFloat(s, v);
	for (int i = 0; i < 20; i++)
		PutFloat(s, 0);
	static const float out[] = { 0, 40, 0,  0, 0, 0,  0, -15, -30 };		// from each way's cell, the biases: none, o, x
	for (float v : out)
		PutFloat(s, v);
	return s;
}

static std::string
File(const char* name, const std::string& bytes)
{
	std::string path = gFolder + "/" + name;
	FILE* f = fopen(path.c_str(), "wb");
	EXPECT(f != nullptr && fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size());
	if (f != nullptr)
		fclose(f);
	return path;
}

static bool
ModelLoads(const std::string& bytes)
{
	InkReaderModel* model = LoadInkReaderModel(File("damaged.bin", bytes).c_str());
	FreeInkReaderModel(model);
	return model != nullptr;
}

static bool
WordsLoad(const std::string& bytes)
{
	InkReaderWords* words = LoadInkReaderWords(File("damaged.tsv", bytes).c_str());
	FreeInkReaderWords(words);
	return words != nullptr;
}

// `strokes` upright strokes side by side read ==> the readings, "-" for none
static std::string
Read(const InkReaderModel* model, const char* list, long strokes, double* score = nullptr)
{
	InkReaderWords* words = list != nullptr ? LoadInkReaderWords(File("list.tsv", list).c_str()) : nullptr;
	EXPECT(list == nullptr || words != nullptr);
	std::vector<InkReaderPoint> points;
	std::vector<long> counts;
	for (long s = 0; s < strokes; s++)
	{
		points.push_back({ (float) (s * 5), 0 });
		points.push_back({ (float) (s * 5), 20 });
		counts.push_back(2);
	}
	InkReaderWord out[5];
	long n = ReadInk(model, words, points.data(), counts.data(), strokes, out, 5);
	FreeInkReaderWords(words);
	if (score != nullptr && n > 0)
		*score = out[0].fScore;
	return n > 0 ? out[0].fText : "-";
}

// one piece of ink ==> whether anything was read
static bool
Reads(const InkReaderModel* model, const std::vector<InkReaderPoint>& points, const std::vector<long>& counts)
{
	InkReaderWord out[5];
	return ReadInk(model, nullptr, points.data(), counts.data(), (long) counts.size(), out, 5) > 0;
}

// "x" or whatever, from `strokes` upright strokes, taught `times` times ==> how often it was learnt
static long
Teach(InkReaderModel* model, const char* text, long strokes, long times)
{
	std::vector<InkReaderPoint> points;
	std::vector<long> counts;
	for (long s = 0; s < strokes; s++)
	{
		points.push_back({ (float) (s * 5), 0 });
		points.push_back({ (float) (s * 5), 20 });
		counts.push_back(2);
	}
	long learnt = 0;
	for (long i = 0; i < times; i++)
		learnt += LearnInkWord(model, points.data(), counts.data(), strokes, text);
	return learnt;
}

static std::string
Bytes(const std::string& path)
{
	std::string s;
	FILE* f = fopen(path.c_str(), "rb");
	for (int c; f != nullptr && (c = fgetc(f)) != EOF; )
		s += (char) c;
	if (f != nullptr)
		fclose(f);
	return s;
}

static void
TestLearning(const std::string& tiny)
{
	const std::string modelPath = File("taught.bin", tiny), path = gFolder + "/hand.bin";
	remove(path.c_str());
	InkReaderModel* model = LoadInkReaderModel(modelPath.c_str());
	InkReaderModel* other = LoadInkReaderModel(modelPath.c_str());
	EXPECT(model != nullptr && other != nullptr);
	const char* both = "o\nx\n\t2\n";
	double was = 0, now = 0, back = 0;
	Read(model, "oo\n\t1\n", 2, &was);

	// what cannot be learnt changes nothing: nothing said, a letter it has not, ink too short for the word
	EXPECT(Teach(model, "", 1, 1) == 0 && Teach(model, "oz", 1, 1) == 0 && Teach(model, std::string(72, 'o').c_str(), 1, 1) == 0);
	EXPECT(Teach(model, std::string(30, 'o').c_str(), 1, 1) == 0 && Teach(model, "o", 0, 1) == 0);
	Read(model, "oo\n\t1\n", 2, &now);
	EXPECT(now == was && InkWordsLearnt(model) == 0);

	// a hand whose upright stroke is an "x": learnt, and forgotten
	EXPECT(Teach(model, "x", 1, 1500) == 1500 && InkWordsLearnt(model) == 1500);
	EXPECT(Read(model, both, 1) == "x");
	// kept in a file, and taken up again by the same network
	EXPECT(!LoadInkWords(other, path.c_str()) && SaveInkWords(model, path.c_str()) && LoadInkWords(other, path.c_str()));
	EXPECT(InkWordsLearnt(other) == 1500 && Read(other, both, 1) == "x");
	EXPECT(SaveInkWords(other, path.c_str()));			// in the old one's place
	EXPECT(!SaveInkWords(model, (gFolder + "/no/such/folder").c_str()));
	ForgetInkWords(model);
	EXPECT(InkWordsLearnt(model) == 0 && Read(model, "oo\n\t1\n", 2, &back) == "oo" && back == was);

	// one from another network, cut short, too long, or with any byte changed: refused, and nothing changed
	std::string s = tiny, one;
	PutFloat(one, 21);
	InkReaderModel* third = LoadInkReaderModel(File("taught.bin", s.replace(26 + 16 * 4, 4, one)).c_str());
	EXPECT(third != nullptr && !LoadInkWords(third, path.c_str()));
	FreeInkReaderModel(third);
	const std::string kept = Bytes(path);
	EXPECT(kept.size() == 28 + 9 * 4 + 8);
	for (size_t n = 0; n < kept.size(); n++)
	{
		EXPECT(!LoadInkWords(model, File("hand.bin", kept.substr(0, n)).c_str()));
		std::string bad = kept;
		bad[n] ^= 0x10;
		EXPECT(!LoadInkWords(model, File("hand.bin", bad).c_str()));
	}
	EXPECT(!LoadInkWords(model, File("hand.bin", kept + "x").c_str()));
	EXPECT(InkWordsLearnt(model) == 0 && Read(model, both, 1) == "o");
	EXPECT(LoadInkWords(model, File("hand.bin", kept).c_str()) && Read(model, both, 1) == "x");

	// taught the opposite again and again, it stays whole and learns that too
	for (int i = 0; i < 200; i++)
		EXPECT(Teach(model, i % 2 == 0 ? "xo" : "ox", 2, 1) == 1);
	EXPECT(Teach(model, "o", 1, 1500) == 1500 && Read(model, both, 1) == "o");
	FreeInkReaderModel(model);
	FreeInkReaderModel(other);
}

int
main(int argc, char** argv)
{
	if (argc < 2)
	{
		fprintf(stderr, "test_InkReader <folder>\n");
		return 2;
	}
	gFolder = argv[1];
	const std::string tiny = TinyModel();
	InkReaderModel* model = LoadInkReaderModel(File("model.bin", tiny).c_str());
	EXPECT(model != nullptr);
	File("words.tsv", "o\t4.5\noo\nooo\n\t3\n");
	EXPECT(LoadInkReaderModel("no/such/file") == nullptr && LoadInkReaderWords("no/such/file") == nullptr);
	if (model == nullptr)
		return 1;

	// read: letter by letter, then by the list
	double score = 0;
	EXPECT(Read(model, nullptr, 1) == "o" && Read(model, nullptr, 3) == "ooo");
	EXPECT(Read(model, "o\noo\n\t2\n", 1) == "o");
	EXPECT(Read(model, "o\noo\n\t2\n", 2, &score) == "oo" && fabs(score) < 0.01);
	EXPECT(Read(model, "o\noo\t2.5\n\t2\n", 2, &score) == "oo" && fabs(score - 2.5) < 0.01);		// a bonus
	EXPECT(Read(model, "o\n\t1\n", 2, &score) == "oo" && fabs(score + 8) < 0.01);					// not listed: 4 a letter

	// ink there is nothing to read in, or too much of it
	EXPECT(!Reads(model, {}, {}));
	EXPECT(!Reads(model, { { 1, 1 } }, { 0 }));
	EXPECT(Reads(model, { { 1, 1 } }, { 0, 1, 0 }));
	EXPECT(Reads(model, { { 5, 5 }, { 5, 5 }, { 5, 5 } }, { 3 }));
	for (float odd : { NAN, INFINITY, -INFINITY })
	{
		EXPECT(!Reads(model, { { 0, 0 }, { odd, 5 }, { 0, 9 } }, { 3 }));
		EXPECT(!Reads(model, { { 0, 0 }, { 5, odd }, { 0, 9 } }, { 3 }));
	}
	EXPECT(!Reads(model, { { 0, 0 }, { 3e38f, 0 }, { -3e38f, 1e-30f } }, { 3 }));
	EXPECT(!Reads(model, std::vector<InkReaderPoint>(5000, { 1, 1 }), std::vector<long>(5000, 1)));

	// damaged networks: cut short anywhere, too long, a number that is none, odd letters
	for (size_t n = 0; n < tiny.size(); n++)
		EXPECT(!ModelLoads(tiny.substr(0, n)));
	EXPECT(!ModelLoads(tiny + "x"));
	for (size_t at = 26; at < tiny.size(); at += 4)
	{
		std::string s = tiny, bad;
		PutFloat(bad, at % 8 == 2 ? NAN : INFINITY);
		EXPECT(!ModelLoads(s.replace(at, 4, bad)));
	}
	for (char letter : { '\0', '\n', '\x80', 'x' })
	{
		std::string s = tiny;
		s[24] = letter;
		EXPECT(!ModelLoads(s));
	}
	// numbers too big to multiply: loaded, and nothing is read
	std::string big = tiny, huge;
	PutFloat(huge, 3e38f);
	for (size_t at = 26; at < big.size(); at += 4)
		big.replace(at, 4, huge);
	InkReaderModel* bigModel = LoadInkReaderModel(File("damaged.bin", big).c_str());
	EXPECT(bigModel != nullptr && Read(bigModel, "o\n\t1\n", 2) == "-");
	FreeInkReaderModel(bigModel);

	// damaged lists: cut short anywhere, or with anything else in them
	const std::string list = "o\t4.5\noo\nooo\t-1\n\t3\n";
	EXPECT(WordsLoad(list));
	for (size_t n = 0; n < list.size(); n++)
		EXPECT(!WordsLoad(list.substr(0, n)));
	for (const char* bad : { "\t0\n", "o\n\t2\n", "o\noo\n\t1\n", "o\n\t1\noo\n", "o\tnan\n\t1\n", "o\tinf\n\t1\n", "o\t1e300\n\t1\n",
							 "o\tx\n\t1\n", "o\t1x\n\t1\n", "o\t\n\t1\n", "O\n\t1\n", "\xf6\n\t1\n", "o\n\n\t1\n" })
		EXPECT(!WordsLoad(bad));
	EXPECT(!WordsLoad(std::string("o\0\n\t1\n", 6)));
	EXPECT(WordsLoad(std::string(67, 'o') + "\n\t1\n"));
	EXPECT(!WordsLoad(std::string(68, 'o') + "\n\t1\n") && !WordsLoad(std::string(5000, 'o') + "\n\t1\n"));

	TestLearning(tiny);
	FreeInkReaderModel(model);
	printf(failures == 0 ? "test_InkReader: all passed\n" : "test_InkReader: FAILED\n");
	return failures != 0;
}
