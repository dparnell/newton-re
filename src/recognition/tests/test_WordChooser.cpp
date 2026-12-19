// The word chooser (recognition/WordChooser.h): which of Rosetta's guesses is
// put first, with the counts the repository has.
//
//   test_WordChooser english-words.bin			the checks
//   test_WordChooser english-words.bin guesses.txt	a choice for each line of
//       a file, "word<TAB>score<TAB>word<TAB>score..." in the order written:
//       how docs/recognition/word-chooser.md's numbers are made
#include "WordChooser.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <initializer_list>
#include <string>

static int failures = 0;
#define EXPECT(cond) do { if (!(cond)) { failures++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

struct Guess { const char* fWord; unsigned short fScore; };

static std::string
Choose(std::initializer_list<Guess> guesses)
{
	char* words[16];
	unsigned short scores[16];
	long n = 0;
	for (const Guess& g : guesses)
	{
		words[n] = (char*) g.fWord;
		scores[n++] = g.fScore;
	}
	char out[72];
	bool other = ChooseWord(words, scores, n, out, sizeof(out));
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
		long n = 0;
		for (char* p = strtok(line, "\t"); p != nullptr && n < 16; p = strtok(nullptr, "\t"))
		{
			char* s = strtok(nullptr, "\t");
			if (s == nullptr)
				break;
			words[n] = p;
			scores[n++] = (unsigned short) atoi(s);
		}
		char out[72];
		ChooseWord(words, scores, n, out, sizeof(out));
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

	printf("word chooser: %d failures\n", failures);
	return failures != 0;
}
