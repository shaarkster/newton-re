/*
	File:		recognition/InkReader.cpp

	Contains:	HOST ONLY: the project's own reader of handwritten words -
				InkReader.h.
*/

#include "InkReader.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>

const double	kPointsPerHeight	= 20;		// the ink's moves are a twentieth of its height
const long		kInputs				= 3;
const long		kBeam				= 32;
const double	kLeastChance		= -10;		// a letter less likely than this at a move is not followed
const double	kUnlistedCost		= 4;		// a letter of what is no listed word
const double	kSymbolCost			= 1;		// a figure or a mark of what has no letter at all (a number, "?", "3,"):
											// 1 found on the owner's writing (0.5 reads "do" as "/O")
const double	kNever				= -1e30;
const long		kMostFrames			= 4000;
const double	kMostBonus			= 100;		// (a word's: the ones in use are up to 4.5)

struct InkReaderModel
{
	long	fLetters, fHidden, fLayers;
	char	fAlphabet[128];
	float*	fWeights;
};


/*------------------------------------------------------------------------
	The network
------------------------------------------------------------------------*/

static uint32_t
Long(const uint8_t* p)
{
	return (uint32_t) p[0] << 24 | (uint32_t) p[1] << 16 | (uint32_t) p[2] << 8 | p[3];
}


InkReaderModel*
LoadInkReaderModel(const char* path)
{
	FILE* f = path != nullptr ? fopen(path, "rb") : nullptr;
	if (f == nullptr)
		return nullptr;
	uint8_t head[24];
	InkReaderModel* model = (InkReaderModel*) calloc(1, sizeof(InkReaderModel));
	bool ok = model != nullptr && fread(head, 1, 24, f) == 24 && memcmp(head, "NINK", 4) == 0 && Long(head + 4) == 1
		   && Long(head + 8) > 0 && Long(head + 8) < 128 && Long(head + 12) > 0 && Long(head + 12) <= 1024
		   && Long(head + 16) > 0 && Long(head + 16) <= 8 && Long(head + 20) == (uint32_t) kInputs;
	if (ok)
	{
		model->fLetters = (long) Long(head + 8);
		model->fHidden = (long) Long(head + 12);
		model->fLayers = (long) Long(head + 16);
		const long h = model->fHidden;
		size_t count = 0;
		for (long layer = 0; layer < model->fLayers; layer++)
			count += (size_t) (2 * 4 * h * ((layer == 0 ? kInputs : 2 * h) + h + 1));
		count += (size_t) ((model->fLetters + 1) * (2 * h + 1));
		model->fWeights = (float*) malloc(count * sizeof(float));
		ok = model->fWeights != nullptr && fread(model->fAlphabet, 1, (size_t) model->fLetters, f) == (size_t) model->fLetters
		  && fread(model->fWeights, sizeof(float), count, f) == count && fgetc(f) == EOF;
		// (the letters are printed into a log, and each has one place)
		for (long i = 0; ok && i < model->fLetters; i++)
			ok = model->fAlphabet[i] >= ' ' && model->fAlphabet[i] <= '~' && memchr(model->fAlphabet, model->fAlphabet[i], (size_t) i) == nullptr;
		for (size_t i = 0; ok && i < count; i++)
		{
			uint32_t bits = Long((const uint8_t*) &model->fWeights[i]);
			memcpy(&model->fWeights[i], &bits, sizeof(bits));
			ok = isfinite(model->fWeights[i]);
		}
	}
	fclose(f);
	if (!ok)
	{
		FreeInkReaderModel(model);
		return nullptr;
	}
	return model;
}


void
FreeInkReaderModel(InkReaderModel* model)
{
	if (model != nullptr)
		free(model->fWeights);
	free(model);
}


// to[0..n) += a * from[0..n): all the network's multiplying, which the
// compiler turns into four or eight at a time
static inline void
AddTimes(float* __restrict to, const float* __restrict from, float a, long n)
{
	for (long i = 0; i < n; i++)
		to[i] += a * from[i];
}


static inline float	Sigmoid(float x)	{ return 1 / (1 + expf(-x)); }


// One layer one way over the frames; `out` is every second half-row
static void
RunLayer(const float* weights, const float* in, long inputs, long hidden, long frames, bool backwards,
		 float* out, long stride, float* work)
{
	const float* byInput = weights;
	const float* byHidden = byInput + inputs * 4 * hidden;
	const float* bias = byHidden + hidden * 4 * hidden;
	float* gates = work;
	float* cell = work + 4 * hidden;
	float* state = work + 5 * hidden;
	memset(cell, 0, (size_t) (2 * hidden) * sizeof(float));
	for (long t = 0; t < frames; t++)
	{
		const long at = backwards ? frames - 1 - t : t;
		memcpy(gates, bias, (size_t) (4 * hidden) * sizeof(float));
		for (long i = 0; i < inputs; i++)
			AddTimes(gates, byInput + i * 4 * hidden, in[at * inputs + i], 4 * hidden);
		for (long i = 0; i < hidden; i++)
			AddTimes(gates, byHidden + i * 4 * hidden, state[i], 4 * hidden);
		for (long i = 0; i < hidden; i++)
		{
			cell[i] = Sigmoid(gates[hidden + i]) * cell[i] + Sigmoid(gates[i]) * tanhf(gates[2 * hidden + i]);
			state[i] = Sigmoid(gates[3 * hidden + i]) * tanhf(cell[i]);
		}
		memcpy(out + at * stride, state, (size_t) hidden * sizeof(float));
	}
}


// The ink as the moves the network reads: its height is made 1, each
// stroke is cut into steps of a twentieth of that, and a move is how far
// right, how far down, and whether it starts a stroke.  nil when there is
// none, or more than a word could have.
static float*
InkMoves(const InkReaderPoint* points, const long* counts, long strokes, long* outFrames)
{
	long total = 0;
	for (long s = 0; s < strokes; s++)
		total += counts[s];
	if (total == 0)
		return nullptr;
	for (long i = 0; i < total; i++)
		if (!isfinite(points[i].fX) || !isfinite(points[i].fY))
			return nullptr;
	double left = points[0].fX, right = left, top = points[0].fY, bottom = top;
	for (long i = 0; i < total; i++)
	{
		left = std::min(left, (double) points[i].fX);
		right = std::max(right, (double) points[i].fX);
		top = std::min(top, (double) points[i].fY);
		bottom = std::max(bottom, (double) points[i].fY);
	}
	double height = bottom - top;
	if (height <= 0)
		height = std::max(right - left, 1.0);
	const double x0 = points[0].fX;

	float* moves = nullptr;
	for (int pass = 0; pass < 2; pass++)
	{
		// (counted first, then made)
		long n = 0;
		double lastX = 0, lastY = 0;
		const InkReaderPoint* p = points;
		for (long s = 0; s < strokes; p += counts[s], s++)
		{
			if (counts[s] == 0)
				continue;
			double length = 0;
			for (long i = 1; i < counts[s]; i++)
				length += hypot((p[i].fX - p[i - 1].fX) / height, (p[i].fY - p[i - 1].fY) / height);
			if (length * kPointsPerHeight > kMostFrames)
				return nullptr;		// (in the first pass, so nothing is made yet)
			const long steps = length > 0 ? std::max(2L, (long) ceil(length * kPointsPerHeight)) : 1;
			if (pass == 0)
			{
				n += steps;
				continue;
			}
			long at = 0;			// the point before the step
			double before = 0, after = 0;	// how far along the stroke it and the next are
			if (counts[s] > 1)
				after = hypot((p[1].fX - p[0].fX) / height, (p[1].fY - p[0].fY) / height);
			for (long k = 0; k < steps; k++, n++)
			{
				const double along = steps > 1 ? (k == steps - 1 ? length : k * (length / (steps - 1))) : 0;
				while (at + 2 < counts[s] && after <= along)
				{
					at++;
					before = after;
					after += hypot((p[at + 1].fX - p[at].fX) / height, (p[at + 1].fY - p[at].fY) / height);
				}
				double x = (p[at].fX - x0) / height, y = (p[at].fY - top) / height;
				if (after > before)
				{
					const double part = std::min(1.0, (along - before) / (after - before));
					x += part * (p[at + 1].fX - p[at].fX) / height;
					y += part * (p[at + 1].fY - p[at].fY) / height;
				}
				moves[n * kInputs] = n > 0 ? (float) (x - lastX) : 0;
				moves[n * kInputs + 1] = n > 0 ? (float) (y - lastY) : 0;
				moves[n * kInputs + 2] = k == 0 ? 1 : 0;
				lastX = x;
				lastY = y;
			}
		}
		if (pass == 0)
		{
			if (n == 0 || n > kMostFrames || (moves = (float*) malloc((size_t) (n * kInputs) * sizeof(float))) == nullptr)
				return nullptr;
			*outFrames = n;
		}
	}
	return moves;
}


float*
InkLetterChances(const InkReaderModel* model, const InkReaderPoint* points, const long* counts, long strokes,
				 long* frames, long* columns)
{
	float* moves = InkMoves(points, counts, strokes, frames);
	if (moves == nullptr)
		return nullptr;
	const long n = *frames, h = model->fHidden, letters = model->fLetters + 1;
	*columns = letters;
	float* in = moves;
	float* a = (float*) malloc((size_t) (n * 2 * h) * sizeof(float));
	float* b = (float*) malloc((size_t) (n * 2 * h) * sizeof(float));
	float* work = (float*) malloc((size_t) (6 * h) * sizeof(float));
	float* chances = (float*) malloc((size_t) (n * letters) * sizeof(float));
	bool ok = a != nullptr && b != nullptr && work != nullptr && chances != nullptr;
	if (ok)
	{
		const float* weights = model->fWeights;
		for (long layer = 0; layer < model->fLayers; layer++)
		{
			const long inputs = layer == 0 ? kInputs : 2 * h;
			const long size = 4 * h * (inputs + h + 1);
			RunLayer(weights, in, inputs, h, n, false, a, 2 * h, work);
			RunLayer(weights + size, in, inputs, h, n, true, a + h, 2 * h, work);
			weights += 2 * size;
			in = a;
			std::swap(a, b);
		}
		for (long t = 0; ok && t < n; t++)
		{
			float* row = chances + t * letters;
			memcpy(row, weights + 2 * h * letters, (size_t) letters * sizeof(float));
			for (long i = 0; i < 2 * h; i++)
				AddTimes(row, weights + i * letters, in[t * 2 * h + i], letters);
			float most = row[0];
			for (long i = 1; i < letters; i++)
				most = std::max(most, row[i]);
			double sum = 0;
			for (long i = 0; i < letters; i++)
				sum += exp((double) (row[i] - most));
			ok = isfinite(sum);		// (weights too big to multiply)
			const float all = most + (float) log(sum);
			for (long i = 0; i < letters; i++)
				row[i] -= all;
		}
	}
	if (!ok)
	{
		free(chances);
		chances = nullptr;
	}
	free(moves);
	free(a);
	free(b);
	free(work);
	return chances;
}


/*------------------------------------------------------------------------
	The words, as a tree of their letters
------------------------------------------------------------------------*/

struct WordNode
{
	int32_t	fChild;		// its first letter after this; 0 for none
	int32_t	fNext;		// the next letter in this one's place; 0 for none
	char	fLetter;
	bool	fEnds;		// a word ends here
	float	fBonus;
};

struct InkReaderWords
{
	WordNode*	fNodes;		// the first is the root
	long		fCount, fRoom;
};


static long
Child(const InkReaderWords* words, long node, char letter)
{
	for (long c = words->fNodes[node].fChild; c != 0; c = words->fNodes[c].fNext)
		if (words->fNodes[c].fLetter == letter)
			return c;
	return 0;
}


static bool
AddWord(InkReaderWords* words, const char* word, float bonus)
{
	long node = 0;
	for (; *word != 0; word++)
	{
		long child = Child(words, node, *word);
		if (child == 0)
		{
			if (words->fCount == words->fRoom)
			{
				long room = words->fRoom * 2;
				WordNode* more = (WordNode*) realloc(words->fNodes, (size_t) room * sizeof(WordNode));
				if (more == nullptr)
					return false;
				words->fNodes = more;
				words->fRoom = room;
			}
			child = words->fCount++;
			WordNode fresh = { 0, words->fNodes[node].fChild, *word, false, 0 };
			words->fNodes[child] = fresh;
			words->fNodes[node].fChild = (int32_t) child;
		}
		node = child;
	}
	words->fNodes[node].fEnds = true;
	words->fNodes[node].fBonus = bonus;
	return true;
}


InkReaderWords*
LoadInkReaderWords(const char* path)
{
	FILE* f = path != nullptr ? fopen(path, "rb") : nullptr;
	if (f == nullptr)
		return nullptr;
	InkReaderWords* words = (InkReaderWords*) calloc(1, sizeof(InkReaderWords));
	if (words != nullptr)
	{
		words->fRoom = 1024;
		words->fCount = 1;
		words->fNodes = (WordNode*) calloc((size_t) words->fRoom, sizeof(WordNode));
	}
	bool ok = words != nullptr && words->fNodes != nullptr;
	// (anything that is not such a line, and the file is damaged: a list that
	// is partly wrong would only read worse, and nobody would know why)
	bool whole = false;
	long count = 0;
	char line[kInkReaderMaxLength + 32];
	while (ok && fgets(line, sizeof(line), f) != nullptr)
	{
		char* end = strchr(line, '\n');
		ok = end != nullptr && !whole;
		if (!ok)
			break;
		*end = 0;
		double number = 0;
		char* tab = strchr(line, '\t');
		if (tab != nullptr)
		{
			*tab = 0;
			number = strtod(tab + 1, &end);
			ok = end != tab + 1 && *end == 0;
		}
		if (line[0] == 0)
		{
			// the last line: how many words there were
			whole = true;
			ok = ok && tab != nullptr && count > 0 && number == count;
			continue;
		}
		for (const char* p = line; ok && *p != 0; p++)
			ok = *p >= ' ' && *p <= '~' && !(*p >= 'A' && *p <= 'Z');
		ok = ok && strlen(line) < (size_t) kInkReaderMaxLength - 4 && fabs(number) <= kMostBonus && AddWord(words, line, (float) number);
		count++;
	}
	ok = ok && whole && !ferror(f);
	fclose(f);
	if (!ok)
	{
		FreeInkReaderWords(words);
		return nullptr;
	}
	return words;
}


void
FreeInkReaderWords(InkReaderWords* words)
{
	if (words != nullptr)
		free(words->fNodes);
	free(words);
}


/*------------------------------------------------------------------------
	The search: at each move the likeliest beginnings of the word so far
------------------------------------------------------------------------*/

enum { kInWord, kMarks, kFree };	// in a listed word; after it, in its end marks; in what is no listed word
									// (kFree's node: 1 once it has a letter, 0 while only figures and marks)

struct Beginning
{
	char	fText[kInkReaderMaxLength];
	int		fLength;
	int		fLast;				// the last letter's column; 0 for none
	int		fKind;
	long	fNode;				// kInWord: where in the tree.  kMarks: how many marks
	double	fBlank, fLetter;	// its chance ending in no letter, and in its last
	double	fBoth;
};

const long	kHashSize	= 16384;
const long	kMostNew	= 8000;


static double
AddChances(double a, double b)
{
	if (a < b)
		std::swap(a, b);
	return b <= kNever / 2 ? a : a + log1p(exp(b - a));
}


struct Search
{
	Beginning	fNew[kMostNew];
	int			fCount;
	int16_t		fHash[kHashSize];

	// The beginning `from` with a letter more (`letter` 0: as it is)
	Beginning*	Find(const Beginning& from, char letter, int kind, long node)
	{
		uint32_t hash = (uint32_t) (kind * 31 + node) * 2654435761u;
		for (int i = 0; i < from.fLength; i++)
			hash = hash * 33 + (unsigned char) from.fText[i];
		if (letter != 0)
			hash = hash * 33 + (unsigned char) letter;
		const int length = from.fLength + (letter != 0);
		for (uint32_t slot = (hash ^ hash >> 15) % kHashSize;; slot = (slot + 1) % kHashSize)
		{
			if (fHash[slot] < 0)
			{
				if (fCount == kMostNew || length >= kInkReaderMaxLength)
					return nullptr;
				fHash[slot] = (int16_t) fCount;
				Beginning& b = fNew[fCount++];
				memcpy(b.fText, from.fText, (size_t) from.fLength);
				if (letter != 0)
					b.fText[length - 1] = letter;
				b.fText[length] = 0;
				b.fLength = length;
				b.fKind = kind;
				b.fNode = node;
				b.fLast = from.fLast;
				b.fBlank = b.fLetter = kNever;
				return &b;
			}
			Beginning& b = fNew[fHash[slot]];
			if (b.fLength == length && b.fKind == kind && b.fNode == node && memcmp(b.fText, from.fText, (size_t) from.fLength) == 0
			 && (letter == 0 || b.fText[length - 1] == letter))
				return &b;
		}
	}
};


long
ReadInk(const InkReaderModel* model, const InkReaderWords* words, const InkReaderPoint* points, const long* counts,
		long strokes, InkReaderWord* out, long room)
{
	long frames, columns;
	float* chances = InkLetterChances(model, points, counts, strokes, &frames, &columns);
	if (chances == nullptr || room < 1)
	{
		free(chances);
		return 0;
	}

	if (words == nullptr)
	{
		// letter by letter: the likeliest at each move
		long last = 0, n = 0;
		double score = 0;
		for (long t = 0; t < frames; t++)
		{
			const float* row = chances + t * columns;
			long best = std::max_element(row, row + columns) - row;
			score += row[best];
			if (best != last && best != 0 && n < kInkReaderMaxLength - 1)
				out[0].fText[n++] = model->fAlphabet[best - 1];
			last = best;
		}
		out[0].fText[n] = 0;
		out[0].fScore = score;
		free(chances);
		return n > 0;
	}

	Search* search = (Search*) malloc(sizeof(Search));
	Beginning* beam = (Beginning*) calloc((size_t) kBeam, sizeof(Beginning));
	long found = 0;
	if (search != nullptr && beam != nullptr)
	{
		const WordNode* nodes = words->fNodes;
		beam[0].fLetter = kNever;
		long held = 1;
		for (long t = 0; t < frames; t++)
		{
			const float* row = chances + t * columns;
			int live[128], lives = 0;
			for (int i = 1; i < columns; i++)
				if (row[i] > kLeastChance)
					live[lives++] = i;
			search->fCount = 0;
			memset(search->fHash, 0xff, sizeof(search->fHash));
			for (long k = 0; k < held; k++)
			{
				const Beginning& b = beam[k];
				const double both = AddChances(b.fBlank, b.fLetter);
				Beginning* same = search->Find(b, 0, b.fKind, b.fNode);
				if (same != nullptr)
				{
					same->fBlank = AddChances(same->fBlank, both + row[0]);
					if (b.fLast != 0)
						// the same letter again with nothing between: still the one
						same->fLetter = AddChances(same->fLetter, b.fLetter + row[b.fLast]);
				}
				const bool atStart = b.fKind == kInWord && b.fNode == 0;
				const bool ends = b.fKind == kInWord && nodes[b.fNode].fEnds;
				for (int j = 0; j < lives; j++)
				{
					const char letter = model->fAlphabet[live[j] - 1];
					auto add = [&](int kind, long node, double more)
					{
						Beginning* next = search->Find(b, letter, kind, node);
						if (next == nullptr)
							return;
						next->fLast = live[j];
						// (a letter twice needs nothing between the two)
						next->fLetter = AddChances(next->fLetter, (live[j] == b.fLast ? b.fBlank : both) + row[live[j]] + more);
					};
					if (b.fKind == kInWord)
					{
						const char small = letter >= 'A' && letter <= 'Z' ? (char) (letter + 'a' - 'A') : letter;
						const long child = small == letter || atStart ? Child(words, b.fNode, small) : 0;
						if (child != 0)
							add(kInWord, child, 0);
					}
					if ((ends || (b.fKind == kMarks && b.fNode < 2) || b.fKind == kFree) && strchr(".,?!;:\"'", letter) != nullptr)
						add(kMarks, b.fKind == kMarks ? b.fNode + 1 : 1, ends ? nodes[b.fNode].fBonus : 0);
					if ((atStart || b.fKind == kFree) && letter != ' ')
					{
						const bool isLetter = (letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z');
						const long hasLetter = isLetter || (b.fKind == kFree && b.fNode == 1);
						add(kFree, hasLetter, -(isLetter || hasLetter ? kUnlistedCost : kSymbolCost));
					}
				}
			}
			int order[kMostNew];
			for (int i = 0; i < search->fCount; i++)
			{
				order[i] = i;
				search->fNew[i].fBoth = AddChances(search->fNew[i].fBlank, search->fNew[i].fLetter);
			}
			held = std::min((long) search->fCount, kBeam);
			std::partial_sort(order, order + held, order + search->fCount, [&](int a, int b)
				{
					const double x = search->fNew[a].fBoth, y = search->fNew[b].fBoth;
					return x != y ? x > y : a < b;
				});
			for (long i = 0; i < held; i++)
				beam[i] = search->fNew[order[i]];
		}

		// what is a whole word, the same spelling come by two ways added up
		for (long k = 0; k < held; k++)
		{
			const Beginning& b = beam[k];
			if (b.fLength == 0 || (b.fKind == kInWord && !nodes[b.fNode].fEnds))
				continue;
			const double score = AddChances(b.fBlank, b.fLetter) + (b.fKind == kInWord ? nodes[b.fNode].fBonus : 0);
			long at = 0;
			while (at < found && strcmp(out[at].fText, b.fText) != 0)
				at++;
			if (at < found)
				out[at].fScore = AddChances(out[at].fScore, score);
			else if (found < room || score > out[found - 1].fScore)
			{
				at = found < room ? found++ : found - 1;
				memcpy(out[at].fText, b.fText, sizeof(b.fText));
				out[at].fScore = score;
			}
			std::sort(out, out + found, [](const InkReaderWord& x, const InkReaderWord& y) { return x.fScore > y.fScore; });
		}
	}
	free(search);
	free(beam);
	free(chances);
	return found;
}
