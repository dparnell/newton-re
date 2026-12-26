// The host's word reader (recognition/WordReader.h): MyScript's JSON read
// as a word and its alternatives, and those put before Rosetta's.
#include "WordReader.h"

#include <stdio.h>
#include <string.h>
#include <string>

static int failures = 0;
#define EXPECT(cond) do { if (!(cond)) { failures++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static std::string
Read(const char* json)
{
	WordReaderAnswer answer;
	if (!ParseMyScriptWord(json, &answer))
		return answer.fCount == 0 ? "-" : "?";
	std::string s;
	for (long i = 0; i < answer.fCount; i++)
		s += (i > 0 ? "|" : "") + std::string(answer.fWords[i]);
	return s;
}

static int		gUsed = 0;
static void		Use(bool on)	{ gUsed = on; }
static int		gInkUsed = 0;
static void		UseInk(bool on)	{ gInkUsed = on; }

int
main()
{
	// a word as the service answers it
	EXPECT(Read("{\"result\":{\"bounding-box\":{\"height\":6.9,\"x\":9.4},\"candidates\":[],\"empty\":false,"
				"\"label\":\"the\",\"words\":[{\"bounding-box\":{\"x\":9.4},\"candidates\":[\"the\",\"The\",\"tha\"],"
				"\"first-char\":0,\"label\":\"the\"}],\"y\":0.0},\"transform\":{\"xx\":12.5}}") == "the|The|tha");
	// a comma after it goes with each candidate
	EXPECT(Read("{\"result\":{\"words\":[{\"candidates\":[\"winter\",\"Winter\"],\"label\":\"winter\"},"
				"{\"candidates\":[\",\",\".\"],\"label\":\",\"}],\"label\":\"winter,\"}}") == "winter,|Winter,");
	// two words are not a word; nor is nothing, or an error
	EXPECT(Read("{\"result\":{\"label\":\"some times\",\"words\":[]}}") == "-");
	EXPECT(Read("{\"result\":{\"label\":\"a\\nb\"}}") == "-");
	EXPECT(Read("{\"result\":{\"label\":\"\",\"words\":[]}}") == "-");
	EXPECT(Read("{\"exception\":{\"message\":\"x\"}}") == "-");
	EXPECT(Read("") == "-");
	EXPECT(Read("not json") == "-");
	// cut short anywhere, it is no answer and no crash
	std::string whole = "{\"result\":{\"words\":[{\"candidates\":[\"a\\u0041\",\"b\"],\"label\":\"a\"}],\"label\":\"a\"}}";
	EXPECT(Read(whole.c_str()) == "a|aA|b");
	for (size_t n = 0; n < whole.size() - 2; n++)
		EXPECT(Read(whole.substr(0, n).c_str()) == "-");
	// into Mac Roman: a curly apostrophe is made straight, as Rosetta's is;
	// a word with a letter there is no byte for is dropped
	EXPECT(Read("{\"result\":{\"label\":\"it\xE2\x80\x99s\"}}") == "it's");
	EXPECT(Read("{\"result\":{\"label\":\"\xCE\xB3\"}}") == "-");
	// brackets too deep
	EXPECT(Read(("{\"result\":" + std::string(5000, '[')).c_str()) == "-");

	// put before Rosetta's
	WordReaderAnswer answer;
	answer.fCount = 2;
	strcpy(answer.fWords[0], "the");
	strcpy(answer.fWords[1], "The");
	char* words[] = { (char*) "Me", (char*) "the", (char*) "Mc" };
	unsigned short scores[] = { 120, 300, 410 };
	const char* out[5];
	unsigned short outScores[5];
	EXPECT(MergeReaderWords(&answer, words, scores, 3, out, outScores, 5) == 4);
	EXPECT(strcmp(out[0], "the") == 0 && strcmp(out[1], "The") == 0 && strcmp(out[2], "Me") == 0 && strcmp(out[3], "Mc") == 0);
	EXPECT(outScores[0] == 120 && outScores[1] == 120 && outScores[2] == 120 && outScores[3] == 410);
	EXPECT(MergeReaderWords(&answer, words, scores, 3, out, outScores, 1) == 1);

	// a word where Rosetta had none: not a letter, a sign or a number, which
	// is what a drawing is read as
	static const struct { const char* word; bool rescues; } kRescues[] = {
		{ "to", true }, { "well.", true }, { "it's", true }, { "\x8et\x8e", true }, { "O", false }, { "a.", false },
		{ "", false }, { "90", false }, { "*", false }, { "a(so", false }, { "o'", false }, { "\xa5\xa5", false } };
	for (const auto& r : kRescues)
	{
		strcpy(answer.fWords[0], r.word);
		EXPECT(ReaderWordRescues(&answer) == r.rescues);
	}
	answer.fCount = 0;
	EXPECT(!ReaderWordRescues(&answer));
	EXPECT(!ReaderWordRescuesSurely(&answer));
	// ... with "Rosetta + Ink" a longer word, and one our reader is fairly sure of
	static const struct { const char* word; float chance; bool rescues; } kSure[] = {
		{ "evening", -2.4f, true }, { "well.", -4, true }, { "well.", -4.1f, false }, { "don't", 3, true },
		{ "the", 3, false }, { "Newton", -6.4f, false }, { "1234", 3, false }, { "a(sort", 3, false } };
	answer.fCount = 1;
	for (const auto& r : kSure)
	{
		strcpy(answer.fWords[0], r.word);
		answer.fChances[0] = r.chance;
		EXPECT(ReaderWordRescuesSurely(&answer) == r.rescues);
	}
	EXPECT(!RescuingInk());					// off until turned on
	RescueInk(true);
	EXPECT(RescuingInk());
	RescueInk(false);

	// each reader is on while it is used or compared, and turned once
	static const SWordReader host = { "x", "X", Use, nullptr, nullptr, nullptr, false };
	static const SWordReader ink = { "i", "I", UseInk, nullptr, nullptr, nullptr, true };
	UseWordsBy(kWordsByHost);
	EXPECT(WordsBy() == kWordsByRosetta);	// there is none
	SetHostWordReader(&host);
	SetInkWordReader(&ink);
	UseWordsBy(kWordsByHost);
	EXPECT(WordsBy() == kWordsByHost && gUsed == 1 && gInkUsed == 0);
	CompareWordReaders(true);
	EXPECT(ComparingWordReaders() && gUsed == 1 && gInkUsed == 1);
	UseWordsBy(kWordsByInkReader);
	EXPECT(WordsBy() == kWordsByInkReader && gUsed == 1 && gInkUsed == 1);
	CompareWordReaders(false);
	EXPECT(gUsed == 0 && gInkUsed == 1);
	EXPECT(!CanReadWordsBy(kWordsByBoth));	// (no counts to choose by)
	UseWordsBy(kWordsByBoth);
	EXPECT(WordsBy() == kWordsByRosetta && gInkUsed == 0);
	UseWordsBy(99);
	EXPECT(WordsBy() == kWordsByRosetta);
	UseWordsBy(kWordsByHost);
	SetHostWordReader(nullptr);
	EXPECT(WordsBy() == kWordsByRosetta && gUsed == 0);

	printf(failures == 0 ? "test_WordReader: all passed\n" : "test_WordReader: FAILED\n");
	return failures != 0;
}
