/*
	File:		host/HostDictation.h

	Contains:	Dictation: what was said, from the thread that listens to the
				Newton's caret.  A queue of finished phrases, the rules of when
				one may be typed, and the log.

				Plain C++ with no Newton and no speech library in it, so that
				it is tested with made-up phrases (test_HostDictation.cpp) and
				so that the two sides' headers stay apart.  Built with
				NEWTON_DICTATION (cmake/Dictation.cmake).
*/

#ifndef __HOSTDICTATION_H
#define __HOSTDICTATION_H
#include <stdint.h>

// a line of the transcript as the engine gives it (times: seconds of the sound it was fed)
struct DictationLine { uint64_t id; bool complete; const char* utf8; double start, duration; };

// what typing needs of the Newton; all called on the Newton's own task
struct DictationTarget
{
	virtual bool		HasCaret() = 0;
	virtual bool		InPassword() = 0;
	virtual char16_t	CharBefore() = 0;				// 0: nothing before the caret
	virtual char16_t	CharAfter() = 0;				// 0: nothing after it
	virtual bool		Has(char16_t c) = 0;			// whether the Newton has the character
	virtual bool		Type(const char16_t* text) = 0;	// false: it could not be typed
	virtual void		Notice(const char* text) = 0;	// a short message to the user
	virtual ~DictationTarget() {}
};

const int kDictationMost = 200;				// phrases kept while there is no caret
const long kDictationLogMost = 64 * 1024;	// the log's limit, bytes

// whether the microphone still hears: its samples stop when the system takes the stream away,
// and are all exactly 0 while another application has the microphone
struct DictationEar { uint64_t came; double cameAt; bool silent; };
enum DictationHeard { kDictationHears, kDictationGone, kDictationSilent, kDictationBack };
const double kDictationGoneAfter = 3;		// seconds without a sample
const uint64_t kDictationSilentAfter = 16000 * 10;	// samples of 0
// came: samples in all; zeros: how many of the last ones were 0.  Silent and Back are said once each
DictationHeard	DictationHear(DictationEar& ear, uint64_t came, uint64_t zeros, double now);

// whether dictation listens, and why it stopped.  One owner: the listener says
// what is so; everything else only says what is wanted
enum DictationState { kDictationOff, kDictationStarting, kDictationListening };
enum DictationWhy
{
	kWhyNone, kWhyTap, kWhyAway, kWhyAsleep, kWhyQuiet, kWhyMicGone, kWhyFailed, kWhyNoMic, kWhyNoPermission,
	kWhyNoModel,		// the speech files are not there
	kWhyRecording,		// the Newton's recorder has the microphone
	kWhyNoRecording		// dictation has it: the recorder gets silence
};
void DictationQuietAfter(double seconds);	// it stops after so long without a finished phrase (120; tests)

// the microphone and the speech engine, as the listener uses them (host/android/HostSpeech.cpp; a made-up one in the tests)
struct DictationEngine
{
	virtual bool		Away() = 0;				// the application left
	virtual bool		Asleep() = 0;			// the Newton asleep
	virtual bool		MayRecord() = 0;
	virtual void		AskToRecord() = 0;
	virtual DictationWhy Load() = 0;			// the model (loaded once, kept); kWhyNone: it is there
	virtual bool		Open() = 0;				// the microphone, started
	virtual DictationWhy Step() = 0;			// a little sound taken and read (or a short wait); kWhyNone: go on
	virtual void		Close() = 0;			// what was said queued, the microphone let go
	virtual ~DictationEngine() {}
};

void			DictationWant(bool on);				// the button, a key over the cable
bool			DictationWanted(void);
DictationState	DictationShown(void);
void			DictationOnce(DictationEngine&);	// one dictation, from wanted to off
void			DictationServe(DictationEngine&);	// the listener's thread: sleeps until wanted; never returns
void			DictationOnNews(void (*wake)(void));// how the Newton is woken
void			DictationTell(DictationWhy why);	// a message for the user (the first not yet shown is kept)
DictationWhy	DictationTakeMessage(void);			// kWhyNone: none
const char*		DictationWords(DictationWhy why);
bool			DictationTakeChanged(void);			// the state changed since last asked
// the microphone belongs to whoever took it first
enum DictationMicUser { kMicNobody, kMicDictation, kMicRecorder };
bool			DictationMicTake(DictationMicUser who);
void			DictationMicGive(DictationMicUser who);

// every time below is in seconds of one monotonic clock
double	DictationNow(void);
void	DictationFiles(const char* dir);				// where dictation.log (and, asked for, phrases.txt) go
void	DictationStart(double now, bool wantText);		// a new dictation: line ids begin anew
// finished lines queued, each once; lost: seconds of sound dropped so far
void	DictationLines(const DictationLine* lines, uint64_t count, double soundStart, double lost, double now);
void	DictationLog(const char* format, ...) __attribute__((format(printf, 1, 2)));	// never any words
void	DictationCaret(bool inPassword, double now);	// at each change of the caret
bool	DictationPending(void);							// something waits for the Newton: phrases, a message, a new state
bool	DictationKickDue(double now);					// the Newton is to be woken (once per cause)
void	DictationRetry(void);							// the Newton could not be asked: wake it again later
bool	DictationSpoke(void);							// phrases came since last asked
void	DictationType(DictationTarget& target, double now);	// the queue typed, if it may be
void	DictationReset(void);							// (tests)
#endif
