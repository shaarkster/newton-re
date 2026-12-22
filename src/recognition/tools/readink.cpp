// readink: the ink reader (recognition/InkReader.h) on files of strokes.
//
//   readink ink-model.bin words.tsv file.strokes...
//   readink --chances ink-model.bin file.strokes		the letters' chances, a row for each move
//   readink --all ink-model.bin words.tsv file.strokes...	every reading, "word/score" (the score
//											a natural logarithm), after the name and before the time
//   readink --learn wait ink-model.bin words.tsv list	learning a hand as newton does: the list's words in
//											turn ("file.strokes<TAB>what it says" lines), each read, and
//											learnt once `wait` more have been
//
// A .strokes file has a line for each point, "x y ms flag": flag 0 the pen
// down, 1 moved, 2 up.  words.tsv is LoadInkReaderWords'; "-" reads letter by
// letter.  Prints "name<TAB>reading<TAB>ms" for each, and the times at the end.
#include "../InkReader.h"

#include <algorithm>
#include <chrono>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

static bool
Strokes(const char* path, std::vector<InkReaderPoint>& points, std::vector<long>& counts)
{
	FILE* f = fopen(path, "rb");
	if (f == nullptr)
		return false;
	points.clear();
	counts.clear();
	char line[256];
	float x, y, ms;
	int flag;
	while (fgets(line, sizeof(line), f) != nullptr)
		if (sscanf(line, "%f %f %f %d", &x, &y, &ms, &flag) == 4)
		{
			if (flag == 0)
				counts.push_back(0);
			if (counts.empty())
				continue;
			points.push_back({x, y});
			counts.back()++;
		}
	fclose(f);
	return !points.empty();
}

static int
Learn(long wait, const char* modelPath, const char* wordsPath, const char* listPath)
{
	struct Written { std::vector<InkReaderPoint> points; std::vector<long> counts; std::string text; };
	InkReaderModel* model = LoadInkReaderModel(modelPath);
	InkReaderWords* words = LoadInkReaderWords(wordsPath);
	FILE* list = fopen(listPath, "rb");
	if (model == nullptr || words == nullptr || list == nullptr)
	{
		fprintf(stderr, "readink: cannot read the model, the words or the list\n");
		return 1;
	}
	std::vector<Written> written;
	std::vector<double> times;
	char line[4096];
	while (fgets(line, sizeof(line), list) != nullptr)
	{
		line[strcspn(line, "\r\n")] = 0;
		char* text = strchr(line, '\t');
		if (text == nullptr)
			continue;
		*text++ = 0;
		Written w;
		w.text = text;
		if (!Strokes(line, w.points, w.counts))
		{
			fprintf(stderr, "readink: cannot read %s\n", line);
			return 1;
		}
		InkReaderWord out[5];
		const long n = ReadInk(model, words, w.points.data(), w.counts.data(), (long) w.counts.size(), out, 5);
		printf("%s\t%s\n", text, n > 0 ? out[0].fText : "");
		written.push_back(w);
		if ((long) written.size() <= wait)
			continue;
		const Written& ripe = written[written.size() - 1 - (size_t) wait];
		auto start = std::chrono::steady_clock::now();
		LearnInkWord(model, ripe.points.data(), ripe.counts.data(), (long) ripe.counts.size(), ripe.text.c_str());
		times.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
	}
	fclose(list);
	std::sort(times.begin(), times.end());
	if (!times.empty())
		fprintf(stderr, "%ld learnt: median %.1f ms, most %.1f ms\n", InkWordsLearnt(model), times[times.size() / 2], times.back());
	FreeInkReaderWords(words);
	FreeInkReaderModel(model);
	return 0;
}

int
main(int argc, char** argv)
{
	const bool chances = argc > 1 && strcmp(argv[1], "--chances") == 0;
	if (chances)
		argv++, argc--;
	const bool learn = argc == 6 && strcmp(argv[1], "--learn") == 0;
	if (learn)
		return Learn(atol(argv[2]), argv[3], argv[4], argv[5]);
	const bool all = argc > 1 && strcmp(argv[1], "--all") == 0;
	if (all)
		argv++, argc--;
	if (argc < 3)
	{
		fprintf(stderr, "readink [--chances | --all] ink-model.bin words.tsv|- file.strokes...\n       readink --learn wait ink-model.bin words.tsv list\n");
		return 2;
	}
	InkReaderModel* model = LoadInkReaderModel(argv[1]);
	if (model == nullptr)
	{
		fprintf(stderr, "readink: cannot read the model %s\n", argv[1]);
		return 1;
	}
	std::vector<InkReaderPoint> points;
	std::vector<long> counts;
	if (chances)
	{
		long frames, columns;
		float* c = Strokes(argv[2], points, counts) ? InkLetterChances(model, points.data(), counts.data(), (long) counts.size(), &frames, &columns) : nullptr;
		for (long t = 0; c != nullptr && t < frames; t++)
			for (long i = 0; i < columns; i++)
				printf("%.6g%c", c[t * columns + i], i + 1 < columns ? '\t' : '\n');
		return c == nullptr;
	}
	InkReaderWords* words = nullptr;
	if (strcmp(argv[2], "-") != 0 && (words = LoadInkReaderWords(argv[2])) == nullptr)
	{
		fprintf(stderr, "readink: cannot read the words %s\n", argv[2]);
		return 1;
	}
	std::vector<double> times, network;
	for (int i = 3; i < argc; i++)
	{
		std::string name = argv[i];
		name = name.substr(name.find_last_of('/') + 1);
		name = name.substr(0, name.find('.'));
		if (!Strokes(argv[i], points, counts))
			continue;
		auto start = std::chrono::steady_clock::now();
		long frames, columns;
		free(InkLetterChances(model, points.data(), counts.data(), (long) counts.size(), &frames, &columns));
		auto middle = std::chrono::steady_clock::now();
		InkReaderWord out[16];			// (--all: up to 16, else the best of 5, as newton asks)
		long n = ReadInk(model, words, points.data(), counts.data(), (long) counts.size(), out, all ? 16 : 5);
		auto end = std::chrono::steady_clock::now();
		double ms = std::chrono::duration<double, std::milli>(end - middle).count();
		times.push_back(ms);
		network.push_back(std::chrono::duration<double, std::milli>(middle - start).count());
		if (all)
		{
			printf("%s", name.c_str());
			for (long k = 0; k < n; k++)
				printf("\t%s/%.3f", out[k].fText, out[k].fScore);
			printf("\t%.0f\n", ms);
		}
		else
			printf("%s\t%s\t%.0f\n", name.c_str(), n > 0 ? out[0].fText : "", ms);
	}
	if (!times.empty())
	{
		std::sort(times.begin(), times.end());
		std::sort(network.begin(), network.end());
		fprintf(stderr, "%zu read: median %.1f ms (the network %.1f), most %.1f ms\n", times.size(), times[times.size() / 2],
				network[network.size() / 2], times.back());
	}
	return 0;
}
