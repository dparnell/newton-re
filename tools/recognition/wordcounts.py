#!/usr/bin/env python3
"""Make the word chooser's data: how common English words and word pairs are.

Purpose: src/recognition/data/english-words.bin, which recognition/WordChooser.cpp
reads to choose among the printing recogniser's guesses for a word.

Inputs:
  - the English sentences of Tatoeba (https://tatoeba.org, CC BY 2.0 FR),
    https://downloads.tatoeba.org/exports/per_language/eng/eng_sentences.tsv.bz2
  - the Newton's own word lists, romsrc/lexicons/gEnum*.words
  - --leave-out: texts of a recognition test; every sentence sharing four
    words in a row with one is skipped, so that the test stays fair
Output: the file (big-endian on every host):
    'NWCH', version 1, words, pairs, total count of words        (5 longs)
    the words, sorted by byte, each with a zero at its end; length first (long)
    a byte of flags for each word: 1 = on the Newton's lists
    a byte of count for each word: 0 = never met, else 1 + 10 log2(count)
    a short for each word: the pairs it starts
    the pairs, in that order: second word (3 bytes), count (1 byte, as above)
  "<s>" is the start of a sentence, "<n>" any number.

Invocation:
    python3 tools/recognition/wordcounts.py eng_sentences.tsv.bz2 \\
        -o src/recognition/data/english-words.bin [--leave-out text.txt]...
"""
import argparse, bz2, collections, math, re, struct
from pathlib import Path

LEXICONS = Path(__file__).resolve().parents[2] / 'romsrc/lexicons'
SKIP = {'gEnum80Empty', 'gEnum80Letters', 'gEnum80prefixes', 'gEnum80suffixes'}	# no words of their own


def tokens(line):
    return ['<n>' if t[0].isdigit() else t
            for t in re.findall(r"[a-z]+(?:'[a-z]+)*|\d+", line.lower().replace('\u2019', "'"))]


def listed(folder):
    words = set()
    for f in sorted(Path(folder).glob('gEnum*.words')):
        if f.stem in SKIP:
            continue
        for l in open(f, encoding='latin-1'):
            if l.strip() and l[0] not in '#$' and not l.startswith('type '):
                words.add(l.split('\t')[0].strip().lower())
    return {w for w in words if re.fullmatch(r"[a-z]+(?:'[a-z]+)?", w)}


def small(n):
    return 0 if n == 0 else min(255, 1 + round(10 * math.log2(n)))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('sentences')
    ap.add_argument('-o', '--output', required=True)
    ap.add_argument('--lexicons', default=LEXICONS)
    ap.add_argument('--leave-out', action='append', default=[])
    ap.add_argument('--words', type=int, default=20, help='an unlisted word is kept when met this often')
    ap.add_argument('--pairs', type=int, default=3, help='a pair is kept when met this often')
    args = ap.parse_args()

    skip = set()
    for f in args.leave_out:
        t = tokens(' '.join(l for l in open(f, encoding='utf-8', errors='replace') if l[0] not in '#['))
        skip |= {tuple(t[i:i + 4]) for i in range(len(t) - 3)}
    words, pairs, left = collections.Counter(), collections.Counter(), 0
    for l in bz2.open(args.sentences, 'rt', encoding='utf-8'):
        t = tokens(l.rstrip('\n').split('\t')[2])
        if skip and any(tuple(t[i:i + 4]) in skip for i in range(len(t) - 3)):
            left += 1
            continue
        t = ['<s>'] + t
        words.update(t)
        pairs.update(zip(t, t[1:]))

    lists = listed(args.lexicons)
    vocabulary = sorted(lists | {w for w, n in words.items() if n >= args.words})
    index = {w: i for i, w in enumerate(vocabulary)}
    starts = [[] for _ in vocabulary]
    for (a, b), n in pairs.items():
        if n >= args.pairs and a in index and b in index:
            starts[index[a]].append((index[b], small(n)))
    strings = b''.join(w.encode('ascii') + b'\0' for w in vocabulary)
    out = struct.pack('>4s4L', b'NWCH', 1, len(vocabulary), sum(map(len, starts)), sum(words.values()))
    out += struct.pack('>L', len(strings)) + strings
    out += bytes(1 if w in lists else 0 for w in vocabulary)
    out += bytes(small(words[w]) for w in vocabulary)
    out += struct.pack('>%dH' % len(starts), *map(len, starts))
    for s in starts:
        for b, n in sorted(s):
            out += struct.pack('>L', b << 8 | n)
    Path(args.output).write_bytes(out)
    print('%d words, %d pairs, %d bytes; %d sentences left out' % (len(vocabulary), sum(map(len, starts)), len(out), left))


if __name__ == '__main__':
    main()
