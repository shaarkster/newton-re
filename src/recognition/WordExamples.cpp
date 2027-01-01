/*
	File:		recognition/WordExamples.cpp

	Contains:	HOST ONLY: the examples of the writer's hand - WordExamples.h.

				The file: "NWEX", a version (1), then a record for each word, the
				oldest first: its length, a checksum (FNV-1a) of it, and it.  A
				record: 1 byte, 1 for another picked and 2 for underlined (else it is one of the
				1 in 20 sample of the plain words); 2, its strokes; each
				stroke's count of points (2) and the points in eighths of a
				pixel, the first whole (2 and 2 bytes), then steps of one byte
				each, -128 announcing a whole point; Rosetta's guesses (a count,
				then text and score); the ink reader's (text and chance in
				256ths); what was written; what it is now.  A text is a length
				byte and Mac Roman.  Numbers are little-endian.
*/

#include "WordExamples.h"
#include "WordReader.h"

#include <ctype.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <fcntl.h>
#include <unistd.h>
#endif

namespace {

const size_t	kHeader		= 8;
const char		kMagic[kHeader + 1] = "NWEX\1\0\0\0";
const size_t	kMostRecord	= 60000;		// (a word of 20,000 points and more is not kept)
const long		kWaiting	= 240;			// words noted, not yet settled (those underlined wait to be dealt with)

struct Waiting
{
	unsigned long	fKey;
	uint8_t*		fData;					// the record so far; nil for an empty place
	size_t			fSize;
	size_t			fWritten;				// where the written text's length byte is; 0 until the guesses are in
	unsigned long	fAge;
};

Waiting			gWaiting[kWaiting];
unsigned long	gAge = 0;
long			gNotedInk = 0;
bool			gKeep = false;
char			gFile[1100] = "";
long			gCount = -1;				// words in the file, -1 until it has been looked at
size_t			gBytes = 0;


// what a writing of the whole file left, when newton was ended in the middle of it
void
DropNew(void)
{
	if (gFile[0] == 0)
		return;
	char temp[sizeof(gFile) + 8];
	snprintf(temp, sizeof(temp), "%s.new", gFile);
	remove(temp);
}


void
Drop(Waiting* w)
{
	free(w->fData);
	w->fData = nullptr;
}


Waiting*
Find(unsigned long key)
{
	for (Waiting& w : gWaiting)
		if (w.fData != nullptr && w.fKey == (key & 0x1fffffff))
			return &w;
	return nullptr;
}


uint32_t
Sum(const uint8_t* p, size_t size)
{
	uint32_t sum = 2166136261u;
	while (size-- > 0)
		sum = (sum ^ *p++) * 16777619u;
	return sum;
}


uint8_t*	Put16(uint8_t* p, long v)		{ p[0] = (uint8_t) v; p[1] = (uint8_t) (v >> 8); return p + 2; }
uint8_t*	Put32(uint8_t* p, uint32_t v)	{ return Put16(Put16(p, v & 0xffff), v >> 16); }
long		Get16(const uint8_t* p)			{ return (int16_t) (p[0] | p[1] << 8); }
uint32_t	Get32(const uint8_t* p)			{ return (uint32_t) p[0] | (uint32_t) p[1] << 8 | (uint32_t) p[2] << 16 | (uint32_t) p[3] << 24; }


uint8_t*
PutText(uint8_t* p, const char* text)
{
	size_t n = strlen(text);
	if (n > 71)
		n = 71;
	*p++ = (uint8_t) n;
	memcpy(p, text, n);
	return p + n;
}


short
Eighths(float v)
{
	const float e = v * 8;
	return !(e > -32000) ? -32000 : e > 32000 ? 32000 : (short) lroundf(e);
}


bool
Same(const char* a, const char* b)			// capitals apart
{
	while (*a != 0 && tolower((unsigned char) *a) == tolower((unsigned char) *b))
		a++, b++;
	return *a == 0 && *b == 0;
}


// The whole records of the file read into memory ==> its bytes (to be freed), the
// size of the header and the whole records, and how many; nil when there is no such file
uint8_t*
ReadWhole(const char* path, size_t* whole, long* count, bool* damaged)
{
	*whole = 0;
	*count = 0;
	*damaged = false;
	FILE* f = fopen(path, "rb");
	if (f == nullptr)
		return nullptr;
	// (more than it is ever let grow to is no file of ours)
	const size_t room = kMostExampleBytes + kMostRecord + 64;
	uint8_t* data = (uint8_t*) malloc(room);
	const size_t size = data != nullptr ? fread(data, 1, room, f) : 0;
	fclose(f);
	if (data == nullptr || size < kHeader || memcmp(data, kMagic, kHeader) != 0)
	{
		*damaged = true;
		return data;
	}
	size_t at = kHeader;
	while (size - at >= 8)
	{
		const size_t n = Get32(data + at);
		if (n == 0 || n > kMostRecord || n > size - at - 8 || Sum(data + at + 8, n) != Get32(data + at + 4))
			break;
		at += 8 + n;
		(*count)++;
	}
	*whole = at;
	*damaged = at != size;
	return data;
}


bool
WriteNew(const char* path, const uint8_t* data, size_t size)
{
	char temp[sizeof(gFile) + 8];
	snprintf(temp, sizeof(temp), "%s.new", path);
	remove(temp);
#ifndef _WIN32
	const int fd = open(temp, O_WRONLY | O_CREAT | O_EXCL, 0600);
	FILE* f = fd >= 0 ? fdopen(fd, "wb") : nullptr;
	if (f == nullptr && fd >= 0)
		close(fd);
#else
	FILE* f = fopen(temp, "wb");
#endif
	if (f == nullptr)
		return false;
	bool ok = fwrite(kMagic, 1, kHeader, f) == kHeader && fwrite(data, 1, size, f) == size;
	ok = fclose(f) == 0 && ok;
#ifdef _WIN32
	if (ok)
		remove(path);
#endif
	ok = ok && rename(temp, path) == 0;
	if (!ok)
		remove(temp);
	return ok;
}


// The file read, and written anew when it is damaged or has no room for `more`
// bytes: the oldest words go until nine tenths are left.  ==> whether it can be added to
bool
MakeRoom(size_t more)
{
	if (gCount >= 0 && gCount < kMostExamples && gBytes + more <= (size_t) kMostExampleBytes)
		return true;
	size_t whole;
	long count;
	bool damaged;
	uint8_t* data = ReadWhole(gFile, &whole, &count, &damaged);
	if (data == nullptr)
	{
		FILE* there = fopen(gFile, "rb");
		if (there != nullptr)
		{
			fclose(there);
			return false;				// (no memory to read it with: it stays as it is)
		}
		if (!WriteNew(gFile, nullptr, 0))
			return false;
		gCount = 0;
		gBytes = kHeader;
		return true;
	}
	size_t from = kHeader;
	if (whole < kHeader)
		whole = kHeader;
	const bool full = count >= kMostExamples || whole + more > (size_t) kMostExampleBytes;
	while (full && count > 0 && (count > kMostExamples * 9 / 10 || whole - from + more > (size_t) kMostExampleBytes * 9 / 10))
	{
		from += 8 + Get32(data + from);
		count--;
	}
	bool ok = true;
	if (damaged || from > kHeader)
		ok = WriteNew(gFile, data + from, whole - from);
	free(data);
	gCount = ok ? count : -1;
	gBytes = kHeader + (whole - from);
	return ok;
}


// Added to the end; a failure loses this word, and the file is looked at anew the next time
void
Append(const uint8_t* data, size_t size)
{
	if (gFile[0] == 0 || !MakeRoom(size + 8))
		return;
	uint8_t head[8];
	Put32(Put32(head, (uint32_t) size), Sum(data, size));
	FILE* f = fopen(gFile, "r+b");			// (never made here: only WriteNew makes it, for its owner alone)
	bool ok = f != nullptr && fseek(f, 0, SEEK_END) == 0 && fwrite(head, 1, 8, f) == 8 && fwrite(data, 1, size, f) == size;
	if (f != nullptr)
		ok = fclose(f) == 0 && ok;
	if (ok)
		gCount++, gBytes += size + 8;
	else
		gCount = -1;
}

}	// namespace


void
HostExamplesSetFile(const char* storePath)
{
	const int n = storePath != nullptr ? snprintf(gFile, sizeof(gFile), "%s.examples", storePath) : 0;
	if (n <= 0 || (size_t) n >= sizeof(gFile))
		gFile[0] = 0;
	DropNew();
	gCount = -1;
}


void
HostKeepExamples(bool on)
{
	gKeep = on;
	if (!on)
		for (Waiting& w : gWaiting)
			Drop(&w);
}


bool	HostKeepingExamples(void)		{ return gKeep; }


void
HostExamplesForget(void)
{
	for (Waiting& w : gWaiting)
		Drop(&w);
	if (gFile[0] != 0)
		remove(gFile);
	DropNew();
	gCount = -1;
}


long	HostExamplesNoted(void)		{ return gNotedInk; }


long
HostExamplesCount(void)
{
	long count = 0;
	if (gFile[0] != 0)
		HostExamplesRead(gFile, [](void* n, const WordExample& word) { *(long*) n += word.fUnderlined; }, &count);
	return count;
}


void
HostExampleInk(unsigned long key, const WordReaderPoint* points, const long* counts, long strokes)
{
	if (!gKeep || strokes <= 0 || strokes > 0x7fff)
		return;
	long total = 0;
	for (long i = 0; i < strokes; i++)
	{
		if (counts[i] < 0 || counts[i] > 0x7fff)
			return;
		total += counts[i];
	}
	const size_t most = 3 + (size_t) strokes * 2 + (size_t) total * 5;
	if (most > kMostRecord - 4000)
		return;
	uint8_t* data = (uint8_t*) malloc(most);
	if (data == nullptr)
		return;
	uint8_t* p = data;
	*p++ = 0;
	p = Put16(p, strokes);
	const WordReaderPoint* q = points;
	for (long i = 0; i < strokes; i++)
	{
		p = Put16(p, counts[i]);
		long x = 0, y = 0;
		for (long j = 0; j < counts[i]; j++, q++)
		{
			const long nx = Eighths(q->fX), ny = Eighths(q->fY), dx = nx - x, dy = ny - y;
			if (j > 0 && dx > -128 && dx < 128 && dy > -128 && dy < 128)
				*p++ = (uint8_t) dx, *p++ = (uint8_t) dy;
			else
			{
				if (j > 0)
					*p++ = 0x80;
				p = Put16(Put16(p, nx), ny);
			}
			x = nx;
			y = ny;
		}
	}
	// in the place of an earlier noting of it, else of an empty or the oldest
	Waiting* place = Find(key);
	for (Waiting& w : gWaiting)
		if (place == nullptr && w.fData == nullptr)
			place = &w;
	if (place == nullptr)
	{
		place = &gWaiting[0];
		for (Waiting& w : gWaiting)
			if (w.fAge < place->fAge)
				place = &w;
	}
	Drop(place);
	place->fKey = key & 0x1fffffff;
	place->fData = data;
	place->fSize = (size_t) (p - data);
	place->fWritten = 0;
	place->fAge = ++gAge;
	gNotedInk++;
}


bool
HostExampleSampled(unsigned long key)
{
	// (the keys are times: mixed, so that no rhythm of writing decides)
	uint32_t x = (uint32_t) (key & 0x1fffffff);
	x = (x ^ (x >> 16)) * 0x45d9f3bu;
	x = (x ^ (x >> 16)) * 0x45d9f3bu;
	return (x ^ (x >> 16)) % 20 == 0;
}


void
HostExampleGuesses(unsigned long key, bool underlined, char** words, const unsigned short* scores, long count,
				   const char* const* ours, const float* chances, long ourCount, const char* written)
{
	Waiting* w = Find(key);
	if (w == nullptr || w->fWritten != 0)
		return;
	if (!underlined && !HostExampleSampled(key))
	{
		Drop(w);
		return;
	}
	count = count < 10 ? count : 10;
	ourCount = ourCount < 5 ? ourCount : 5;
	uint8_t* data = (uint8_t*) realloc(w->fData, w->fSize + (size_t) (count + ourCount + 1) * 75 + 2);
	if (data == nullptr)
	{
		Drop(w);
		return;
	}
	w->fData = data;
	data[0] = underlined ? 2 : 0;
	uint8_t* p = data + w->fSize;
	*p++ = (uint8_t) count;
	for (long i = 0; i < count; i++)
		p = Put16(PutText(p, words[i]), scores[i]);
	*p++ = (uint8_t) ourCount;
	for (long i = 0; i < ourCount; i++)
	{
		const float c = chances[i] * 256;
		p = Put16(PutText(p, ours[i]), !(c > -32000) ? -32000 : c > 32000 ? 32000 : (long) c);
	}
	w->fWritten = (size_t) (p - data);
	w->fSize = (size_t) (PutText(p, written) - data);
}


bool
HostExampleWaiting(unsigned long key)
{
	const Waiting* w = Find(key);
	return w != nullptr && w->fWritten != 0;
}


void
HostExampleSettle(unsigned long key, const char* final, bool repaired)
{
	Waiting* w = Find(key);
	if (w == nullptr || w->fWritten == 0)
		return;
	const size_t length = w->fData[w->fWritten];
	char written[72];
	memcpy(written, w->fData + w->fWritten + 1, length);
	written[length] = 0;
	const bool left = Same(written, final);
	bool known = left || repaired;
	// among the guesses? (their texts follow the strokes: found by their length bytes)
	const uint8_t* p = w->fData + 3;
	for (long i = 0, strokes = Get16(w->fData + 1); i < strokes; i++)
	{
		long n = Get16(p);
		p += 2;
		if (n > 0)
			for (p += 4, n--; n > 0; n--)
				p += *p == 0x80 ? 5 : 2;
	}
	for (int whose = 0; !known && whose < 2; whose++)
		for (long n = *p++; n > 0; n--)
		{
			char guess[72];
			memcpy(guess, p + 1, *p);
			guess[*p] = 0;
			known = known || Same(guess, final);
			p += 1 + *p + 2;
		}
	uint8_t* data = known && strlen(final) < 72 ? (uint8_t*) realloc(w->fData, w->fSize + 73) : nullptr;
	if (data != nullptr)
	{
		w->fData = data;
		data[0] = (uint8_t) ((data[0] & 2) | (left ? 0 : 1));
		Append(data, (size_t) (PutText(data + w->fSize, final) - data));
	}
	Drop(w);
}


long
HostExamplesRead(const char* path, void (*each)(void* context, const WordExample& word), void* context)
{
	size_t whole;
	long count;
	bool damaged;
	uint8_t* data = ReadWhole(path, &whole, &count, &damaged);
	for (size_t at = kHeader; each != nullptr && at + 8 <= whole; at += 8 + Get32(data + at))
	{
		// (its checksum was right: it is as it was written)
		const uint8_t* p = data + at + 8;
		WordExample word = {};
		word.fPicked = (*p & 1) != 0;
		word.fUnderlined = (*p & 2) != 0;
		word.fStrokes = Get16(p + 1);
		p += 3;
		long x = 0, y = 0;
		for (long i = 0; i < word.fStrokes; i++)
		{
			const long n = Get16(p);
			p += 2;
			for (long j = 0; j < n; j++, word.fPoints++)
			{
				if (j > 0 && *p != 0x80)
					x += (int8_t) p[0], y += (int8_t) p[1], p += 2;
				else
				{
					p += j > 0;
					x = Get16(p), y = Get16(p + 2), p += 4;
				}
				if (word.fPoints == 0)
					word.fFirstX = (short) x, word.fFirstY = (short) y;
				word.fLastX = (short) x, word.fLastY = (short) y;
			}
		}
		for (int whose = 0; whose < 2; whose++)
			for (long n = *p++; n > 0; n--)
				p += 1 + *p + 2;
		memcpy(word.fWritten, p + 1, *p);
		p += 1 + *p;
		memcpy(word.fFinal, p + 1, *p);
		each(context, word);
	}
	free(data);
	return count;
}
